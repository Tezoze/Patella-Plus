# Run in Luau's source folder after it is unpacked (cmake/Luau.cmake). The places where Luau works for long without asking
# for the time (its interrupt), so that a few hundred lines would hold up the client whatever limit src/mods/Machine.cpp
# sets. Each edit must find its text as often as said: an update of Luau that changes one of them stops the configure.

cmake_minimum_required(VERSION 3.28)

function(patella_edit file count old new)
	file(READ "${file}" text)
	string(FIND "${text}" "${new}" done)
	if(NOT done EQUAL -1)
		return()
	endif()
	string(REPLACE "${old}" "" without "${text}")
	string(LENGTH "${text}" before)
	string(LENGTH "${without}" after)
	string(LENGTH "${old}" length)
	math(EXPR expected "${count} * ${length}")
	math(EXPR removed "${before} - ${after}")
	if(NOT removed EQUAL expected)
		message(FATAL_ERROR "LuauPatch.cmake: ${file} doesn't have this ${count} times:\n${old}")
	endif()
	string(REPLACE "${old}" "${new}" text "${text}")
	file(WRITE "${file}" "${text}")
endfunction()

# A string as a number (s + 0, math.max(s)): 11 ms for 16 MB of digits. The longest number that means anything has some
# 330 characters.
patella_edit(VM/src/lobject.cpp 1
"    char* endptr;
    *result = luai_str2num(s, &endptr);"
"    char* endptr;
    if (strnlen(s, 512) == 512) // Patella: a longer text is no number
        return 0;
    *result = luai_str2num(s, &endptr);")

# And shorter ones, 0.05 to 1.4 us each: a file has room for half a million. So every conversion asks for the time first.
# The macro hands each caller's L on.
patella_edit(VM/src/lvm.h 1
"LUAI_FUNC const TValue* luaV_tonumber(const TValue* obj, TValue* n);"
"LUAI_FUNC const TValue* luaV_tonumberchecked(lua_State* L, const TValue* obj, TValue* n); // Patella: asks for the time
#define luaV_tonumber(obj, n) luaV_tonumberchecked(L, obj, n)")
patella_edit(VM/src/lvmutils.cpp 1
"const TValue* luaV_tonumber(const TValue* obj, TValue* n)
{
    double num;
    if (ttisnumber(obj))
        return obj;
"
"const TValue* luaV_tonumberchecked(lua_State* L, const TValue* obj, TValue* n)
{
    double num;
    if (ttisnumber(obj))
        return obj;
    if (ttisstring(obj) && L->global->cb.interrupt) // Patella
        L->global->cb.interrupt(L, -1);
")

# The order of two strings (s < r): 0.4 ms for 16 MB. Long ones leave the fast path and ask for the time.
patella_edit(VM/src/lvmexecute.cpp 4
"else if (ttisstring(ra) && ttisstring(rb))"
"else if (ttisstring(ra) && ttisstring(rb) && tsvalue(ra)->len <= 4096) // Patella: the long ones below")
patella_edit(VM/src/lvmutils.cpp 1
"int luaV_lessthan(lua_State* L, const TValue* l, const TValue* r)
{"
"// Patella: asks for the time before a long comparison
static int comparestrings(lua_State* L, const TString* l, const TString* r)
{
    if (l->len > 4096 && r->len > 4096 && L->global->cb.interrupt)
        L->global->cb.interrupt(L, -1);
    return luaV_strcmp(l, r);
}

int luaV_lessthan(lua_State* L, const TValue* l, const TValue* r)
{")
patella_edit(VM/src/lvmutils.cpp 1 "return luaV_strcmp(tsvalue(l), tsvalue(r)) < 0;" "return comparestrings(L, tsvalue(l), tsvalue(r)) < 0;")
patella_edit(VM/src/lvmutils.cpp 1 "return luaV_strcmp(tsvalue(l), tsvalue(r)) <= 0;" "return comparestrings(L, tsvalue(l), tsvalue(r)) <= 0;")

# ... in a call: up to 8000 values, copied for each of many calls that are only instructions (type(...)).
patella_edit(VM/src/lvmexecute.cpp 1
"                    VM_PROTECT(luaD_checkstack(L, n));
                    VM_CASE_STKID ra = VM_REG(LUAU_INSN_A(insn)); // previous call may change the stack

                    for (int j = 0; j < n; j++)
                        setobj2s(L, ra + j, base - n + j);"
"                    // Patella: asks for the time before many
                    VM_PROTECT(luaD_checkstack(L, n); if (n > 250 && L->global->cb.interrupt) L->global->cb.interrupt(L, -1));
                    VM_CASE_STKID ra = VM_REG(LUAU_INSN_A(insn)); // previous call may change the stack

                    for (int j = 0; j < n; j++)
                        setobj2s(L, ra + j, base - n + j);")

# table.sort without a comparator: a million values take 100 ms and more.
patella_edit(VM/src/ltablib.cpp 1
"static int tsort(lua_State* L)
{"
"// Patella: asks for the time at every 256th comparison
static int lessthanchecked(lua_State* L, const TValue* l, const TValue* r)
{
    static unsigned int count = 0; // of all machines; they are used on one thread
    if (++count % 256 == 0 && L->global->cb.interrupt)
        L->global->cb.interrupt(L, -1);
    return luaV_lessthan(L, l, r);
}

static int tsort(lua_State* L)
{")
patella_edit(VM/src/ltablib.cpp 1 "SortPredicate pred = luaV_lessthan;" "SortPredicate pred = lessthanchecked;")

# An error that pcall, xpcall or coroutine.resume caught: up to 20000 of them may be open, and the code after each may end in
# the next error without a call, a loop or a return.
patella_edit(VM/src/lbaselib.cpp 1
"static int luaB_pcallcont(lua_State* L, int status)
{"
"// Patella: asks for the time before the script goes on after an error
static void checkaftererror(lua_State* L, int status)
{
    if (status != 0 && L->global->cb.interrupt)
        L->global->cb.interrupt(L, -1);
}

static int luaB_pcallcont(lua_State* L, int status)
{
    checkaftererror(L, status);")
patella_edit(VM/src/lbaselib.cpp 1
"static int luaB_xpcallcont(lua_State* L, int status)
{"
"static int luaB_xpcallcont(lua_State* L, int status)
{
    checkaftererror(L, status);")
patella_edit(VM/src/lcorolib.cpp 1
"        lua_error(L); // propagate error
    }
    else
    {"
"        lua_error(L); // propagate error
    }
    else
    {
        if (L->global->cb.interrupt) // Patella: asks for the time before the script goes on after an error
            L->global->cb.interrupt(L, -1);")
