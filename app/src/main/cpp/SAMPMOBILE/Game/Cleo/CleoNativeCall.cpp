#include "CleoInternal.h"

#include <sys/mman.h>
#include <unistd.h>

namespace cleo_internal {

// ---------------------------------------------------------------------------
// Cross-ABI native function call (AAPCS64 / AAPCS32 softfp)
//
// Scripts pass arguments as 32-bit values ('i' = int/pointer, 'f' = float bit
// pattern, 'ref' = pointer to a script variable). On arm64 an integer/pointer
// argument goes in x0-x7 and a float in s0-s7 (separate register banks);
// arguments past the 8th of a class go on the stack in argument order.
// On arm32 (softfp) both classes travel in the core registers r0-r3 + stack,
// so a plain C call through a wide function-pointer type is correct.
// ---------------------------------------------------------------------------

#if defined(__aarch64__)

// cleo_call64_asm(func, xregs[8], fregs[8], stackBuf, stackSize, outFloat)
// x0 = func, x1 = xregs, x2 = fregs, x3 = stackBuf, x4 = stackSize, x5 = outFloat
// Returns integer result in x0; stores float result bits (s0) to *outFloat.
__asm__(
".text\n"
".globl cleo_call64_asm\n"
".type cleo_call64_asm, %function\n"
"cleo_call64_asm:\n"
"    stp x29, x30, [sp, #-48]!\n"
"    mov x29, sp\n"
"    stp x19, x20, [sp, #16]\n"
"    str x21, [sp, #32]\n"
"    mov x19, x0\n"
"    mov x20, x5\n"
"    mov x21, x4\n"
"    mov x9, x1\n"
"    mov x10, x2\n"
"    mov x11, x3\n"
"    ldp x0, x1, [x9]\n"
"    ldp x2, x3, [x9, #16]\n"
"    ldp x4, x5, [x9, #32]\n"
"    ldp x6, x7, [x9, #48]\n"
"    ldr s0, [x10]\n"
"    ldr s1, [x10, #4]\n"
"    ldr s2, [x10, #8]\n"
"    ldr s3, [x10, #12]\n"
"    ldr s4, [x10, #16]\n"
"    ldr s5, [x10, #20]\n"
"    ldr s6, [x10, #24]\n"
"    ldr s7, [x10, #28]\n"
"    cbz x21, 1f\n"
"    add x21, x21, #15\n"
"    and x21, x21, #-16\n"
"    sub sp, sp, x21\n"
"    mov x12, sp\n"
"    mov x13, #0\n"
"2:\n"
"    cmp x13, x21\n"
"    b.ge 3f\n"
"    ldrb w14, [x11, x13]\n"
"    strb w14, [x12, x13]\n"
"    add x13, x13, #1\n"
"    b 2b\n"
"3:\n"
"1:\n"
"    blr x19\n"
"    str s0, [x20]\n"
"    add sp, sp, x21\n"
"    ldr x21, [sp, #32]\n"
"    ldp x19, x20, [sp, #16]\n"
"    ldp x29, x30, [sp], #48\n"
"    ret\n"
".size cleo_call64_asm, .-cleo_call64_asm\n"
);

extern "C" uintptr_t cleo_call64_asm(uintptr_t func, const uint64_t* xregs, const uint32_t* fregs,
                                     const void* stackBuf, size_t stackSize, uint32_t* outFloat);

#elif defined(__arm__)

// 32-bit softfp: integer and float arguments alike travel in r0-r3 + stack,
// so one wide function-pointer type covers both. A separate float-returning
// type is used when the caller wants the float result (s0), since a
// uint32_t-returning type would read r0 instead.
typedef uint32_t (*CleoCall32IntFn)(uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t,
                                    uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t,
                                    uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t,
                                    uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t);
typedef float (*CleoCall32FloatFn)(uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t,
                                   uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t,
                                   uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t,
                                   uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t);
#endif

uintptr_t cleoCallFunction(uintptr_t func, const CleoCallArg* args, int argCount, uint32_t* outFloatBits)
{
	if (!func) return 0;
	if (argCount < 0) argCount = 0;
	if (argCount > 32) argCount = 32;

#if defined(__aarch64__)
	uint64_t xregs[8]{};
	uint32_t fregs[8]{};
	uint8_t stackBuf[512]{};
	size_t stackOff = 0;
	int nInt = 0, nFloat = 0;
	for (int i = 0; i < argCount; ++i) {
		if (args[i].isFloat) {
			uint32_t bits = static_cast<uint32_t>(args[i].value);
			if (nFloat < 8) {
				fregs[nFloat++] = bits;
			} else {
				stackOff = (stackOff + 3) & ~static_cast<size_t>(3);
				if (stackOff + 4 <= sizeof(stackBuf)) memcpy(stackBuf + stackOff, &bits, 4);
				stackOff += 4;
			}
		} else {
			uint64_t v = args[i].value;
			if (nInt < 8) {
				xregs[nInt++] = v;
			} else {
				stackOff = (stackOff + 7) & ~static_cast<size_t>(7);
				if (stackOff + 8 <= sizeof(stackBuf)) memcpy(stackBuf + stackOff, &v, 8);
				stackOff += 8;
			}
		}
	}
	uint32_t dummyFloat = 0;
	return cleo_call64_asm(func, xregs, fregs, stackBuf, stackOff, outFloatBits ? outFloatBits : &dummyFloat);

#elif defined(__arm__)
	uint32_t v[32]{};
	for (int i = 0; i < argCount; ++i) {
		v[i] = static_cast<uint32_t>(args[i].value);
	}
	if (outFloatBits) {
		float fr = reinterpret_cast<CleoCall32FloatFn>(func)(
		    v[0], v[1], v[2], v[3], v[4], v[5], v[6], v[7],
		    v[8], v[9], v[10], v[11], v[12], v[13], v[14], v[15],
		    v[16], v[17], v[18], v[19], v[20], v[21], v[22], v[23],
		    v[24], v[25], v[26], v[27], v[28], v[29], v[30], v[31]);
		uint32_t bits = 0;
		memcpy(&bits, &fr, 4);
		*outFloatBits = bits;
		return bits;
	}
	return reinterpret_cast<CleoCall32IntFn>(func)(
	    v[0], v[1], v[2], v[3], v[4], v[5], v[6], v[7],
	    v[8], v[9], v[10], v[11], v[12], v[13], v[14], v[15],
	    v[16], v[17], v[18], v[19], v[20], v[21], v[22], v[23],
	    v[24], v[25], v[26], v[27], v[28], v[29], v[30], v[31]);

#else
	(void)args;
	(void)outFloatBits;
	return 0;
#endif
}

// ---------------------------------------------------------------------------
// Script address resolution
//
// A 32-bit script value can be:
//   - a registered handle (0AC8 / 0DD1 / 0DD7 / 0DDA / 0A96..0A98) -> real pointer
//   - an image-relative offset (< 0x1000000, CLEO convention) -> base + offset
//   - on 32-bit only: a raw absolute address
//   - with addBase: always base + value
// ---------------------------------------------------------------------------
void* resolveScriptAddr(uint32_t v, bool addBase, size_t* outSize)
{
	if (outSize) *outSize = 0;
	if (addBase) {
		return reinterpret_cast<void*>(g_gtasaBase + static_cast<uintptr_t>(v));
	}
	if (void* p = lookupPtrHandle(v, outSize)) {
		return p;
	}
	if (v != 0 && v < 0x1000000u) {
		return reinterpret_cast<void*>(g_gtasaBase + static_cast<uintptr_t>(v));
	}
#if defined(__arm__)
	return reinterpret_cast<void*>(static_cast<uintptr_t>(v));
#else
	return nullptr;
#endif
}

// ---------------------------------------------------------------------------
// Memory protection (mirrors libcleo's hook_unprotect_range)
// ---------------------------------------------------------------------------
bool cleoUnprotectRange(uintptr_t addr, size_t len)
{
	if (!addr || !len) return false;
	const uintptr_t pageSize = static_cast<uintptr_t>(sysconf(_SC_PAGESIZE));
	if (pageSize == 0) return false;
	const uintptr_t start = addr & ~(pageSize - 1);
	const uintptr_t end = (addr + len + pageSize - 1) & ~(pageSize - 1);
	return mprotect(reinterpret_cast<void*>(start), end - start, PROT_READ | PROT_WRITE | PROT_EXEC) == 0;
}

// ---------------------------------------------------------------------------
// Pattern scanner (port of libcleo's utils_find_pattern_in_module)
//
// Scans only readable ('r') segments of the named library in /proc/self/maps,
// so PROT_NONE guard pages between segments can never fault the scan.
// ---------------------------------------------------------------------------
static uintptr_t findPatternInRange(const uint8_t* data, size_t size, const uint8_t* pattern, const char* mask)
{
	const size_t patLen = strlen(mask);
	if (patLen == 0 || size < patLen) return 0;
	for (size_t i = 0; i <= size - patLen; ++i) {
		bool match = true;
		for (size_t j = 0; j < patLen; ++j) {
			if (mask[j] != '?' && data[i + j] != pattern[j]) {
				match = false;
				break;
			}
		}
		if (match) return reinterpret_cast<uintptr_t>(data + i);
	}
	return 0;
}

uintptr_t cleoFindPatternInLib(const char* libName, const uint8_t* pattern, const char* mask, int matchIndex)
{
	if (!libName || !pattern || !mask) return 0;
	const size_t patLen = strlen(mask);
	if (patLen == 0) return 0;
	if (matchIndex < 1) matchIndex = 1;

	FILE* fp = fopen("/proc/self/maps", "r");
	if (!fp) return 0;

	char line[512];
	int matchesFound = 0;
	uintptr_t result = 0;
	while (fgets(line, sizeof(line), fp)) {
		if (!strstr(line, libName)) continue;
		unsigned long long start = 0, end = 0;
		char perms[8]{};
		if (sscanf(line, "%llx-%llx %7s", &start, &end, perms) != 3) continue;
		if (perms[0] != 'r' || end <= start) continue;

		uintptr_t segCur = static_cast<uintptr_t>(start);
		const uintptr_t segEnd = static_cast<uintptr_t>(end);
		while (segEnd > segCur && static_cast<size_t>(segEnd - segCur) >= patLen) {
			uintptr_t hit = findPatternInRange(reinterpret_cast<const uint8_t*>(segCur),
			                                   static_cast<size_t>(segEnd - segCur), pattern, mask);
			if (!hit) break;
			if (++matchesFound == matchIndex) {
				result = hit;
				break;
			}
			segCur = hit + 1;
		}
		if (result != 0) break;
	}
	fclose(fp);
	return result;
}

// Parses a CLEO pattern string ("AA BB ?? CC" / "AA BB ? CC") into bytes + mask.
// Returns the byte count, or 0 on empty/invalid input.
size_t cleoParsePattern(const std::string& text, uint8_t* outBytes, char* outMask, size_t cap)
{
	size_t len = 0;
	const char* p = text.c_str();
	while (*p && len + 1 < cap) {
		while (*p == ' ') ++p;
		if (!*p) break;
		if (*p == '?') {
			outBytes[len] = 0;
			outMask[len] = '?';
			++len;
			++p;
			if (*p == '?') ++p;
		} else {
			char hexByte[3] = {p[0], p[1] ? p[1] : '\0', '\0'};
			outBytes[len] = static_cast<uint8_t>(strtoul(hexByte, nullptr, 16));
			outMask[len] = 'x';
			++len;
			p += (p[1] ? 2 : 1);
		}
	}
	outMask[len] = '\0';
	return len;
}

// ---------------------------------------------------------------------------
// Guarded memory access for script opcodes
//
// A script read/write must never fault the game on a wild address. Legitimate
// targets are CLEO-owned allocations (0AC8 handles) and game memory inside
// libGTASA.so's mapping (globals, structs, code). Anything else is refused.
// ---------------------------------------------------------------------------
namespace {

uintptr_t g_libRangeStart = 0;
uintptr_t g_libRangeEnd = 0;
bool g_libRangeReady = false;

void initLibRange()
{
	if (g_libRangeReady) return;
	g_libRangeReady = true;
	FILE* fp = fopen("/proc/self/maps", "r");
	if (!fp) return;
	char line[512];
	while (fgets(line, sizeof(line), fp)) {
		if (!strstr(line, "libGTASA.so")) continue;
		unsigned long long start = 0, end = 0;
		if (sscanf(line, "%llx-%llx", &start, &end) != 2) continue;
		if (g_libRangeStart == 0 || start < g_libRangeStart) g_libRangeStart = static_cast<uintptr_t>(start);
		if (end > g_libRangeEnd) g_libRangeEnd = static_cast<uintptr_t>(end);
	}
	fclose(fp);
}

} // namespace

bool cleoIsGameMemory(void* ptr)
{
	initLibRange();
	const uintptr_t p = reinterpret_cast<uintptr_t>(ptr);
	return g_libRangeStart != 0 && p >= g_libRangeStart && p < g_libRangeEnd;
}

bool cleoIsOwnedMemory(void* ptr, size_t size)
{
	const uintptr_t p = reinterpret_cast<uintptr_t>(ptr);
	for (const auto& kv : g_ptrHandles) {
		if (!kv.second.owned || !kv.second.ptr || kv.second.size == 0) continue;
		const uintptr_t base = reinterpret_cast<uintptr_t>(kv.second.ptr);
		if (p >= base && p + size <= base + kv.second.size) return true;
	}
	return false;
}

bool cleoReadMemory(uint32_t addrVal, bool addBase, void* out, size_t size)
{
	if (!out || size == 0 || size > 4) return false;
	size_t bufSize = 0;
	void* ptr = resolveScriptAddr(addrVal, addBase, &bufSize);
	if (!ptr || reinterpret_cast<uintptr_t>(ptr) < 0x1000) return false;
	if (!cleoIsOwnedMemory(ptr, size) && !cleoIsGameMemory(ptr)) return false;
	memcpy(out, ptr, size);
	return true;
}

bool cleoWriteMemory(uint32_t addrVal, bool addBase, const void* data, size_t size, bool unprotect)
{
	if (!data || size == 0 || size > 4) return false;
	size_t bufSize = 0;
	void* ptr = resolveScriptAddr(addrVal, addBase, &bufSize);
	if (!ptr || reinterpret_cast<uintptr_t>(ptr) < 0x1000) return false;
	if (!cleoIsOwnedMemory(ptr, size) && !cleoIsGameMemory(ptr)) return false;
	if (!cleoIsOwnedMemory(ptr, size)) {
		if (!unprotect) return false;
		if (!cleoUnprotectRange(reinterpret_cast<uintptr_t>(ptr), size)) return false;
	}
	memcpy(ptr, data, size);
	__builtin___clear_cache(static_cast<char*>(ptr), static_cast<char*>(ptr) + size);
	return true;
}

} // namespace cleo_internal
