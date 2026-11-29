#pragma once

#include <ldo.h>
#include <string>
#include <lualib.h>
#include <lstate.h>
#include <Luau/Compiler.h>
#include <Luau/BytecodeUtils.h>
#include <Luau/BytecodeBuilder.h>

namespace Execution
{
	std::string CompileScript(std::string Source);

	// Wraps the user source in the xpcall/task.defer harness and compiles it to Luau bytecode.
	// Safe to call from any thread — Luau's compiler owns no shared mutable state and the
	// BytecodeEncoder is stack-local. Returns a bytecode blob suitable for RunBytecode().
	std::string PrepareBytecode(const std::string& Source);

	// Must be called on the game/step thread with a bytecode blob produced by PrepareBytecode.
	// Fast path — only luau_load + pcall of the harness (which itself task.defers the user body).
	void RunBytecode(lua_State* L, const std::string& Bytecode);

	// Back-compat convenience: PrepareBytecode + RunBytecode on the caller's thread.
	// Prefer the split API; this path compiles synchronously and will stall the caller.
	void ExecuteScript(lua_State* L, std::string Script);

	// Installs the global VM interrupt + preresume chain and registers the
	// __byte_coro_mark / __byte_coro_unmark globals. Idempotent. Call once
	// per lua_State lifetime, from the game thread, after Environment::Initialize
	// has brought the sandbox up.
	void InstallCooperativeYielding(lua_State* L);
}
