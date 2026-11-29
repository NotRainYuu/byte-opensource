(function () {
    "use strict";

    const chrome = window.chrome && window.chrome.webview;
    const send = (obj) => chrome && chrome.postMessage(JSON.stringify(obj));

    const $ = (id) => document.getElementById(id);

    const els = {
        status: $("status"),
        hash: $("hash"),
        versions: $("versions"),
        log: $("log"),
        run: $("run"),
        stop: $("stop"),
        refresh: $("refresh"),
        latest: $("latest"),
        fetch: $("fetch"),
        fetchHash: $("fetch-hash"),
        fetchChannel: $("fetch-channel"),
        rows: {
            internal: $("rows-internal"),
            external: $("rows-external"),
            field: $("rows-field"),
            enc: $("rows-enc"),
        },
    };

    // ---- tabs -------------------------------------------------------------
    document.querySelectorAll(".tab").forEach((btn) => {
        btn.addEventListener("click", () => {
            document.querySelectorAll(".tab").forEach((t) => t.classList.remove("active"));
            document.querySelectorAll(".tab-pane").forEach((p) => p.classList.remove("active"));
            btn.classList.add("active");
            document.querySelector(`.tab-pane[data-pane="${btn.dataset.tab}"]`).classList.add("active");
        });
    });

    // ---- status pill ------------------------------------------------------
    function setStatus(label, cls) {
        els.status.textContent = label;
        els.status.className = "status" + (cls ? " " + cls : "");
    }

    // ---- log --------------------------------------------------------------
    function appendLog(level, message) {
        const line = document.createElement("div");
        line.className = "line";
        const lvl = document.createElement("span");
        lvl.className = "lvl " + level;
        lvl.textContent = level;
        const txt = document.createElement("span");
        txt.textContent = message;
        line.appendChild(lvl);
        line.appendChild(txt);
        els.log.appendChild(line);
        els.log.scrollTop = els.log.scrollHeight;
    }

    // ---- results ----------------------------------------------------------
    function appendResult(ev) {
        const container = els.rows[ev.category];
        if (!container) return;
        const row = document.createElement("div");
        row.className = "result-row";
        const g = document.createElement("span"); g.className = "group"; g.textContent = ev.group;
        const s = document.createElement("span"); s.className = "slug";  s.textContent = ev.slug;
        const v = document.createElement("span"); v.className = "val";   v.textContent = ev.value;
        const n = document.createElement("span"); n.className = "note";  n.textContent = ev.note || "";
        row.appendChild(g); row.appendChild(s); row.appendChild(v); row.appendChild(n);
        container.appendChild(row);
    }

    function clearResults() {
        for (const k of Object.keys(els.rows)) {
            els.rows[k].textContent = "";
        }
        els.log.textContent = "";
    }

    // ---- versions ---------------------------------------------------------
    function renderVersions(items) {
        els.versions.textContent = "";
        items.forEach((v) => {
            const row = document.createElement("div");
            row.className = "version-item";
            row.innerHTML = `<span class="h mono">${v.hash}</span>
                             <span class="v">${v.file_version}</span>`;
            row.addEventListener("click", () => {
                document.querySelectorAll(".version-item").forEach((r) => r.classList.remove("active"));
                row.classList.add("active");
                els.hash.value = v.hash;
            });
            els.versions.appendChild(row);
        });
    }

    // ---- controls ---------------------------------------------------------
    function run() {
        clearResults();
        setStatus("running", "running");
        const mode = (document.querySelector("input[name=mode]:checked") || {}).value || "auto";
        const profile = ($("profile") || {}).value || "standard";
        const rawSections = !!($("rawSections") || {}).checked;
        const dumpVtables = !!($("dumpVtables") || {}).checked;
        const dumpTables  = !!($("dumpTables") || {}).checked;
        const anchors = (($("anchors") || {}).value || "")
            .split(/\r?\n/).map(s => s.trim()).filter(Boolean);
        send({ type: "run", hash: els.hash.value.trim(), mode,
               profile, rawSections, dumpVtables, dumpTables, anchors });
    }
    function stop() { send({ type: "stop" }); setStatus("stopped"); }
    function refresh() { send({ type: "listVersions" }); }
    function latest() {
        els.hash.value = "";
        document.querySelectorAll(".version-item").forEach((r) => r.classList.remove("active"));
    }

    function fetchFromCdn() {
        const hash = (els.fetchHash.value || "").trim();
        const channel = els.fetchChannel.value || "";
        setStatus("fetching", "running");
        send({ type: "fetch", hash, channel });
    }

    els.run.addEventListener("click", run);
    els.stop.addEventListener("click", stop);
    els.refresh.addEventListener("click", refresh);
    els.latest.addEventListener("click", latest);
    els.fetch.addEventListener("click", fetchFromCdn);

    // ---- host -> ui -------------------------------------------------------
    if (chrome) {
        chrome.addEventListener("message", (e) => {
            const data = e.data;
            if (!data || !data.type) return;
            if (data.type === "versions") renderVersions(data.items || []);
            else if (data.type === "log") {
                appendLog(data.level || "info", data.message || "");
                if (data.level === "err") setStatus("error", "err");
                if (data.message === "done") setStatus("done", "ok");
            } else if (data.type === "result") appendResult(data);
        });
    }

    // Prime the version list on load.
    setTimeout(refresh, 50);
})();
