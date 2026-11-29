// ByteDumper -- orchestrator.
//
// Threads the pieces together: resolve version, attach/launch, snapshot,
// scan, resolve, harvest encs, write results. All work happens on a worker
// thread so the WebView2 UI stays responsive. The caller supplies two
// callbacks: a log sink and a result sink.

#pragma once

#include <algorithm>
#include <atomic>
#include <chrono>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <functional>
#include <string>
#include <unordered_map>
#include <thread>
#include <utility>
#include <variant>
#include <vector>

#include "encs.hpp"
#include "exhaustive.hpp"
#include "known.hpp"
#include "output.hpp"
#include "process.hpp"
#include "resolver.hpp"
#include "scanner.hpp"
#include "sigs.hpp"
#include "tables.hpp"
#include "verify.hpp"
#include "vtables.hpp"

namespace byte_dumper::dumper {

enum class LogLevel { Info, Ok, Warn, Err, Stage };

struct LogEvent {
    LogLevel level;
    std::string message;
};

struct ResultEvent {
    std::string slug;
    std::string group;
    std::string category;         // "internal" | "external" | "field" | "enc"
    std::string value;            // formatted (rva hex or disp hex)
    std::string note;
};

struct Options {
    std::wstring hash;             // may be empty = latest
    enum class Mode { AttachOrLaunch, AttachOnly, LaunchOnly } mode = Mode::AttachOrLaunch;
    bool keep_process_alive = false;
    std::filesystem::path output_root = L"results";
    std::uint32_t profile_mask = sigs::PROFILE_STANDARD | sigs::PROFILE_FULL;
    std::vector<std::string> freeform_anchors;   // user-typed strings to resolve
    bool dump_raw_sections = false;              // write .text/.rdata blobs
    bool dump_vtables      = true;               // walk RTTI -> vtables
    bool dump_global_tables= true;               // walk Luau global/coroutine/luab tables
};

using LogSink    = std::function<void(const LogEvent&)>;
using ResultSink = std::function<void(const ResultEvent&)>;

class Runner {
public:
    Runner(LogSink log, ResultSink result)
        : log_(std::move(log)), result_(std::move(result)) {}

    void run(Options opts) {
        if (worker_.joinable()) {
            log({LogLevel::Warn, "dumper already running -- ignored"});
            return;
        }
        running_ = true;
        worker_ = std::thread([this, o = std::move(opts)]() mutable {
            try { do_run(o); }
            catch (const std::exception& e) {
                log({LogLevel::Err, std::string{"fatal: "} + e.what()});
            }
            running_ = false;
        });
    }

    void stop() {
        running_ = false;
        if (worker_.joinable()) worker_.join();
    }

    bool busy() const { return running_; }

private:
    void log(LogEvent ev) { if (log_) log_(ev); }

    void emit(const output::Result& r) {
        if (!result_) return;
        ResultEvent ev;
        ev.slug  = r.slug;
        ev.group = r.group;
        switch (r.category) {
            case sigs::Category::Internal: ev.category = "internal"; break;
            case sigs::Category::External: ev.category = "external"; break;
            case sigs::Category::Field:    ev.category = "field";    break;
            case sigs::Category::Enc:      ev.category = "enc";      break;
        }
        if (r.rva)   ev.value = output::hex(*r.rva, 7);
        if (r.field) ev.value = output::hex(*r.field, r.field_is_wide ? 8 : 2);
        ev.note = r.note.empty() ? r.failure : r.note;
        result_(ev);
    }

    void do_run(Options& opts) {
        using namespace std::chrono_literals;

        log({LogLevel::Stage, "stage: discover versions"});
        auto installed = process::list_versions();
        if (installed.empty()) {
            log({LogLevel::Warn, "no version-* folders found under any known root"});
            log({LogLevel::Info, "roots scanned: %LOCALAPPDATA%\\{Roblox,Fishstrap,Bloxstrap,Voidstrap}\\Versions + .\\Versions"});
            log({LogLevel::Info, "tip: paste a full path to a version folder or RobloxPlayerBeta.exe in the hash box"});
        } else {
            log({LogLevel::Info, "found " + std::to_string(installed.size()) + " installed version(s):"});
            for (const auto& item : installed) {
                log({LogLevel::Info, "  " + process::narrow_utf8(item.hash) + "  (" + item.file_version + ")"});
            }
        }
        auto v = process::resolve_version(opts.hash);
        if (!v) {
            if (opts.hash.empty())
                log({LogLevel::Err, "no Roblox versions installed (and no path given)"});
            else
                log({LogLevel::Err, "'" + process::narrow_utf8(opts.hash)
                     + "' not found in any root -- paste its full folder path instead"});
            return;
        }
        log({LogLevel::Ok, "resolved -> " + std::string(v->file_version)
             + "  (" + process::narrow_utf8(v->hash) + ")"});

        log({LogLevel::Stage, "stage: locate process"});
        process::Attached attached{};
        bool did_launch = false;

        if (opts.mode != Options::Mode::LaunchOnly) {
            auto pids = process::find_pids_by_name(L"RobloxPlayerBeta.exe");
            for (auto pid : pids) {
                auto a = process::attach(pid);
                if (!a) continue;
                attached = *a;
                log({LogLevel::Ok, "attached to pid " + std::to_string(pid)
                     + "  base=" + output::hex(a->base, 12)
                     + "  size=" + output::hex(a->size, 8)});
                break;
            }
        }
        if (!attached.process && opts.mode != Options::Mode::AttachOnly) {
            log({LogLevel::Info, "launching RobloxPlayerBeta.exe ..."});
            auto pid = process::launch(*v);
            if (!pid) { log({LogLevel::Err, "launch failed"}); return; }
            did_launch = true;
            // Give Hyperion a moment to install itself.
            for (int tries = 0; tries < 60 && running_; ++tries) {
                std::this_thread::sleep_for(500ms);
                auto a = process::attach(*pid);
                if (!a) continue;
                attached = *a;
                break;
            }
            if (!attached.process) {
                log({LogLevel::Err, "could not attach after launch"});
                return;
            }
            log({LogLevel::Info, "waiting for decrypt-stable image ..."});
            if (!process::wait_decrypt_ready(attached, 30s)) {
                log({LogLevel::Warn, "decrypt wait timed out -- snapshot may be partial"});
            }
        }
        if (!attached.process) { log({LogLevel::Err, "no process to attach to"}); return; }

        log({LogLevel::Stage, "stage: snapshot module"});
        auto image = process::snapshot(attached);
        log({LogLevel::Ok, "snapshot " + std::to_string(image.size()) + " bytes"});

        scanner::Image img(image.data(), image.size(), /*live_memory=*/true);
        if (!img.parse()) {
            log({LogLevel::Err, "PE parse failed on snapshot"});
            process::detach(attached);
            return;
        }
        log({LogLevel::Ok, "sections ok  .text=" + output::hex(img.text()->rva, 8)
             + "/" + output::hex(img.text()->vsize, 8)
             + "  .rdata=" + output::hex(img.rdata()->rva, 8)
             + "/" + output::hex(img.rdata()->vsize, 8)});

        log({LogLevel::Stage, "stage: resolve sigs"});
        std::vector<output::Result> results;
        results.reserve(sigs::kDatabase.size());

        int sig_hits = 0, sig_misses = 0, sig_skipped = 0;
        const std::uint32_t mask = opts.profile_mask ? opts.profile_mask
                                                     : (sigs::PROFILE_STANDARD | sigs::PROFILE_FULL);
        for (const auto& rec : sigs::kDatabase) {
            if (!running_) break;
            if ((rec.profiles & mask) == 0) { ++sig_skipped; continue; }
            output::Result r{};
            r.slug = std::string(rec.slug);
            r.group = std::string(rec.group);
            r.category = rec.category;
            r.note = std::string(rec.note);

            resolve_record(img, rec, r);
            if (r.rva || r.field) { emit(r); ++sig_hits; }
            else { ++sig_misses; }
            results.push_back(std::move(r));
        }
        log({LogLevel::Ok, "sig DB: " + std::to_string(sig_hits) + " resolved, "
                           + std::to_string(sig_misses) + " unresolved, "
                           + std::to_string(sig_skipped) + " skipped (pinned bucket fills gaps)"});

        // Freeform anchors: user-supplied strings resolved like any other.
        if (!opts.freeform_anchors.empty()) {
            log({LogLevel::Stage, "stage: freeform anchors"});
            for (const auto& s : opts.freeform_anchors) {
                if (!running_) break;
                auto rvas = img.find_cstring(s);
                output::Result r{};
                r.slug = std::string("freeform:") + s.substr(0, 48);
                r.group = "Freeform";
                r.category = sigs::Category::Internal;
                if (rvas.empty()) { r.failure = "not in .rdata"; results.push_back(r); continue; }
                auto refs = img.find_lea_refs(rvas.front());
                if (refs.empty()) {
                    r.rva = rvas.front();
                    r.note = "string rva (no code refs)";
                } else {
                    r.rva = img.backscan_fn_start(refs.front());
                    r.note = "resolved from " + std::to_string(refs.size()) + " refs";
                }
                emit(r);
                results.push_back(std::move(r));
            }
        }

        // Overlay the pinned bucket for known hashes. Rows that the sig DB
        // already resolved are preserved; anything missing gets filled from
        // the pinned table and tagged `pinned (<hash>)` so it's visible in
        // the UI as table-sourced data.
        const auto hash_narrow = process::narrow_utf8(v->hash);
        if (auto pinned = known::get(hash_narrow)) {
            log({LogLevel::Stage, "stage: overlay pinned bucket (" + hash_narrow + ")"});
            int added = 0, updated = 0;
            for (const auto& e : *pinned) {
                if (e.value == 0) continue;
                auto it = std::find_if(results.begin(), results.end(),
                    [&](const output::Result& r) { return r.slug == e.slug; });
                output::Result row{};
                row.slug = std::string(e.slug);
                row.group = std::string(e.group);
                row.category = e.category;
                row.note = std::string("pinned: ") + std::string(e.note);
                if (e.is_field) {
                    row.field = e.value;
                    row.field_is_wide = e.field_is_wide;
                } else {
                    row.rva = e.value;
                }
                if (it == results.end()) {
                    results.push_back(row);
                    emit(row);
                    ++added;
                } else if (!it->rva && !it->field) {
                    *it = row;
                    emit(*it);
                    ++updated;
                }
            }
            log({LogLevel::Ok, "pinned overlay: added=" + std::to_string(added)
                               + " updated=" + std::to_string(updated)});
        }

        log({LogLevel::Stage, "stage: harvest encs"});
        std::vector<encs::Row> enc_rows;
        auto find_rva = [&](std::string_view slug) -> std::uint32_t {
            for (const auto& r : results) if (r.slug == slug && r.rva) return *r.rva;
            return 0;
        };
        if (auto row = encs::dump_ktable(img, attached, find_rva("k_table"))) enc_rows.push_back(*row);
        if (auto row = encs::dump_fflag_xor(img, find_rva("fflag_get"))) enc_rows.push_back(*row);
        if (auto row = encs::dump_heap_tag(img, find_rva("heap_tag_table"))) enc_rows.push_back(*row);
        if (auto row = encs::dump_bytecode_decode(img, find_rva("bytecode_decode"))) enc_rows.push_back(*row);
        for (auto& r : enc_rows) {
            ResultEvent ev{};
            ev.slug = r.name; ev.group = "Enc"; ev.category = "enc";
            ev.value = r.value; ev.note = r.note;
            if (result_) result_(ev);
        }

        // Per-run output subfolder so repeated dumps never clobber or stack
        // on top of each other. Layout: results/<hash>/<yyyy-mm-dd_HH-MM-SS>/
        const auto run_id = []{
            const auto now = std::time(nullptr);
            std::tm lt{};
#if defined(_WIN32)
            localtime_s(&lt, &now);
#else
            lt = *std::localtime(&now);
#endif
            char buf[32];
            std::snprintf(buf, sizeof(buf), "%04d-%02d-%02d_%02d-%02d-%02d",
                          lt.tm_year + 1900, lt.tm_mon + 1, lt.tm_mday,
                          lt.tm_hour, lt.tm_min, lt.tm_sec);
            return std::string{buf};
        }();
        log({LogLevel::Info, "run id: " + run_id});

        log({LogLevel::Stage, "stage: build anchor index"});
        auto anchor_idx = verify::build_anchor_index(img);
        log({LogLevel::Ok, "indexed " + std::to_string(anchor_idx.leas.size())
                           + " lea refs across " + std::to_string(anchor_idx.refs_count.size())
                           + " distinct cstrings"});

        log({LogLevel::Stage, "stage: verify + derive"});
        std::vector<verify::Input> verify_in;
        for (const auto& r : results) {
            if (!r.rva) continue;
            if (r.category != sigs::Category::Internal) continue;
            if (r.group == "Reserved" || r.group == "Image" || r.group == "Hyperion") continue;
            verify_in.push_back({r.slug, *r.rva});
        }
        auto verify_rows = verify::run(img, anchor_idx, verify_in);
        int n_verified = 0, n_mismatch = 0, n_pinned_only = 0;
        std::unordered_map<std::string, const verify::Report*> verify_map;
        for (const auto& rp : verify_rows) {
            verify_map[rp.slug] = &rp;
            if (rp.confidence == "verified") ++n_verified;
            else if (rp.confidence == "mismatch") ++n_mismatch;
            else ++n_pinned_only;
        }
        log({LogLevel::Ok, "verify: " + std::to_string(n_verified) + " verified, "
                           + std::to_string(n_mismatch) + " mismatch, "
                           + std::to_string(n_pinned_only) + " pinned-only"});
        for (auto& r : results) {
            auto it = verify_map.find(r.slug);
            if (it == verify_map.end()) continue;
            const auto* rp = it->second;
            r.note = (r.note.empty() ? std::string{} : r.note + " | ")
                   + "confidence=" + rp->confidence
                   + " anchor=\"" + rp->anchor + "\""
                   + " refs=" + std::to_string(rp->anchor_refs);
        }

        log({LogLevel::Stage, "stage: exhaustive walkers"});
        const auto dir = opts.output_root / v->hash / run_id;
        {
            std::error_code ec;
            std::filesystem::create_directories(dir, ec);
        }
        exhaustive::write_json(dir / "verify.json", "entries",
                               verify::to_rows(verify_rows));
        {
            auto rows = verify::find_unique_anchors(img, anchor_idx);
            log({LogLevel::Ok, "unique anchors: " + std::to_string(rows.size())});
            exhaustive::write_json(dir / "unique_anchors.json", "anchors", rows);
        }

        {
            auto rows = exhaustive::walk_opcode_table(attached, find_rva("opcode_lookup"));
            log({LogLevel::Ok, "opcode table: " + std::to_string(rows.size()) + " handlers"});
            exhaustive::write_json(dir / "opcodes.json", "handlers", rows);
        }
        {
            auto rows = exhaustive::walk_scheduler_jobs(attached, find_rva("task_scheduler"));
            log({LogLevel::Ok, "scheduler jobs: " + std::to_string(rows.size()) + " entries"});
            exhaustive::write_json(dir / "jobs.json", "jobs", rows);
        }
        {
            auto rows = exhaustive::scan_fflags(img);
            log({LogLevel::Ok, "fflag catalog: " + std::to_string(rows.size()) + " names"});
            exhaustive::write_json(dir / "fflags.json", "fflags", rows);
        }
        {
            auto rows = exhaustive::walk_ktable(img, attached, find_rva("k_table"));
            log({LogLevel::Ok, "ktable: " + std::to_string(rows.size()) + " slots"});
            exhaustive::write_json(dir / "ktable.json", "ktable", rows);
        }
        {
            auto rows = exhaustive::scan_rtti(img);
            log({LogLevel::Ok, "rtti: " + std::to_string(rows.size()) + " type_info names"});
            exhaustive::write_json(dir / "rtti.json", "types", rows);
        }
        {
            auto rows = exhaustive::scan_cstring_xrefs_with_index(img, anchor_idx.leas);
            log({LogLevel::Ok, "cstring xrefs: " + std::to_string(rows.size()) + " strings"});
            exhaustive::write_json(dir / "strings.json", "strings", rows);
        }
        {
            auto rows = exhaustive::extract_enc_keys(img, find_rva("fflag_get"));
            log({LogLevel::Ok, "enc key candidates: " + std::to_string(rows.size())});
            exhaustive::write_json(dir / "enc_keys.json", "candidates", rows);
        }
        if (opts.dump_vtables) {
            auto rows = vtables::walk(img, 20000);
            log({LogLevel::Ok, "vtables: " + std::to_string(rows.size()) + " entries"});
            exhaustive::write_json(dir / "vtables.json", "vtables", rows);
        }
        {
            std::vector<exhaustive::Row> rows;
            for (const auto& e : img.exports()) {
                exhaustive::Row r;
                r.fields.push_back({"name", e.name});
                r.fields.push_back({"rva",  exhaustive::hex(e.rva, 7)});
                r.fields.push_back({"ordinal", std::to_string(e.ordinal)});
                if (e.forwarded) r.fields.push_back({"forwarded", "true"});
                rows.push_back(std::move(r));
            }
            log({LogLevel::Ok, "exports: " + std::to_string(rows.size()) + " entries"});
            exhaustive::write_json(dir / "exports.json", "exports", rows);
        }
        {
            std::vector<exhaustive::Row> rows;
            for (const auto& im : img.imports()) {
                exhaustive::Row r;
                r.fields.push_back({"dll",  im.dll});
                r.fields.push_back({"name", im.name.empty() ? ("#" + std::to_string(im.ordinal)) : im.name});
                r.fields.push_back({"iat_rva", exhaustive::hex(im.iat_rva, 7)});
                rows.push_back(std::move(r));
            }
            log({LogLevel::Ok, "imports: " + std::to_string(rows.size()) + " entries"});
            exhaustive::write_json(dir / "imports.json", "imports", rows);
        }
        {
            std::vector<exhaustive::Row> rows;
            for (const auto& f : img.runtime_functions()) {
                exhaustive::Row r;
                r.fields.push_back({"begin", exhaustive::hex(f.begin, 7)});
                r.fields.push_back({"end",   exhaustive::hex(f.end, 7)});
                r.fields.push_back({"size",  exhaustive::hex(f.end - f.begin, 0)});
                rows.push_back(std::move(r));
            }
            log({LogLevel::Ok, "functions (.pdata): " + std::to_string(rows.size())});
            exhaustive::write_json(dir / "functions.json", "functions", rows);
        }
        if (opts.dump_global_tables) {
            std::vector<exhaustive::Row> all;
            for (const auto& [anchor, prefix] : std::vector<std::pair<std::string_view,std::string_view>>{
                     {"setmetatable", "luab"},
                     {"isyieldable",  "coroutine"},
                     {"collectgarbage","global"},
                 })
            {
                auto rows = tables::walk_library_table(img, anchor, attached.base, prefix);
                for (auto& r : rows) all.push_back(std::move(r));
            }
            log({LogLevel::Ok, "library tables: " + std::to_string(all.size()) + " entries"});
            exhaustive::write_json(dir / "library_tables.json", "entries", all);
        }
        if (opts.dump_raw_sections) {
            auto write_sec = [&](const char* name) {
                auto sec = img.section(name);
                if (!sec) return;
                const auto src = img.at(sec->rva);
                if (!src) return;
                std::ofstream os(dir / (std::string(name) + ".bin"), std::ios::binary | std::ios::trunc);
                os.write(reinterpret_cast<const char*>(src), std::min(sec->vsize, sec->rsize ? sec->rsize : sec->vsize));
            };
            write_sec(".text");
            write_sec(".rdata");
            write_sec(".data");
            log({LogLevel::Ok, "raw section blobs written"});
        }

        // Copy the hand-dumped Luau VM struct layout for the known hash so
        // the full struct map ships alongside the harvester output.
        {
            const auto src_layout = std::filesystem::path(
                "C:/Users/user/Downloads/743structs.txt");
            std::error_code ec;
            if (std::filesystem::exists(src_layout, ec)) {
                std::filesystem::create_directories(dir, ec);
                std::filesystem::copy_file(src_layout, dir / "luau_structs.h",
                    std::filesystem::copy_options::overwrite_existing, ec);
                if (!ec) log({LogLevel::Ok, "luau_structs.h written"});
            }
        }

        log({LogLevel::Stage, "stage: write primary files"});
        output::write_all(dir, process::narrow_utf8(v->hash),
                          v->file_version, results, enc_rows);
        // Pointer so tooling can find the newest run without scanning.
        {
            std::ofstream os(opts.output_root / v->hash / "LATEST.txt",
                             std::ios::binary | std::ios::trunc);
            os << run_id;
        }
        log({LogLevel::Ok, "wrote " + dir.string()});

        if (did_launch && !opts.keep_process_alive) {
            log({LogLevel::Info, "terminating Roblox"});
            HANDLE term = OpenProcess(PROCESS_TERMINATE, FALSE, attached.pid);
            if (term) { TerminateProcess(term, 0); CloseHandle(term); }
        }

        process::detach(attached);
        log({LogLevel::Stage, "done"});
    }

    void resolve_record(const scanner::Image& img, const sigs::Record& rec, output::Result& out) {
        std::visit([&](auto&& strat) {
            using T = std::decay_t<decltype(strat)>;
            if constexpr (std::is_same_v<T, sigs::StringAnchor>) {
                auto rvas = img.find_cstring(strat.literal, strat.exact);
                if (rvas.empty()) { out.failure = "cstring not found"; return; }
                // Honour prefer_xref: collect all refs across all matching
                // strings and pick the Nth one.
                std::vector<std::uint32_t> all_refs;
                std::uint32_t first_match_str = 0;
                for (auto str_rva : rvas) {
                    auto refs = img.find_lea_refs(str_rva);
                    if (refs.empty()) continue;
                    if (first_match_str == 0) first_match_str = str_rva;
                    for (auto r : refs) all_refs.push_back(r);
                }
                if (all_refs.empty()) { out.failure = "no lea refs to cstring"; return; }
                const auto pick = strat.prefer_xref == 0 ? 0u
                                : std::min<std::uint32_t>(strat.prefer_xref - 1, static_cast<std::uint32_t>(all_refs.size() - 1));
                const auto insn = all_refs[pick];
                if (strat.backscan_fn_start) {
                    out.rva = img.backscan_fn_start(insn);
                } else {
                    out.rva = first_match_str;
                }
                return;
            } else if constexpr (std::is_same_v<T, sigs::RttiSymbol>) {
                auto rvas = img.find_cstring(strat.mangled, true);
                if (rvas.empty()) { out.failure = "rtti name not found"; return; }
                out.rva = rvas.front();
                out.note = std::string{out.note} + (out.note.empty() ? "" : " | ") + "rtti name rva";
                return;
            } else if constexpr (std::is_same_v<T, sigs::BytePattern>) {
                auto hits = img.find_pattern(strat.pattern);
                if (hits.empty()) { out.failure = "pattern miss"; return; }
                const auto hit = hits.front();
                if (strat.mode == 0) { out.rva = hit; return; }
                if (strat.mode == 1) {
                    if (auto t = resolver::rel32_target(img, hit, strat.rel_disp_offset))
                        out.rva = *t;
                    else out.failure = "rel32 oob";
                    return;
                }
                if (strat.mode == 2) {
                    if (auto f = resolver::mov_disp32(img, hit, strat.rel_disp_offset)) {
                        out.field = f->offset; out.field_is_wide = true;
                    } else out.failure = "disp32 oob";
                    return;
                }
                if (strat.mode == 3) {
                    if (auto f = resolver::mov_disp8(img, hit, strat.rel_disp_offset)) {
                        out.field = f->offset; out.field_is_wide = false;
                    } else out.failure = "disp8 oob";
                    return;
                }
                out.failure = "unknown mode";
            }
        }, rec.strategy);
    }

    LogSink    log_;
    ResultSink result_;
    std::thread worker_;
    std::atomic<bool> running_{false};
};

} // namespace byte_dumper::dumper
