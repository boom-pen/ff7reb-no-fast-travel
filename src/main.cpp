// No Fast Travel Menu: takes fast travel out of FINAL FANTASY VII REBIRTH's map, the way the game itself does while a
// story section forbids it.
//
// The game has a story flag for that, stfWorldMap_FastTravel_Prohibition2. Three places in the map read it:
//
//   - where the map marks the discovered icons you can fast travel to;
//   - where pressing an icon opens the walk / chocobo / buggy / Tiny Bronco choice;
//   - where pointing at an icon shows the "Fast Travel" button prompt.
//
// The first two read it the same way:
//
//   48 8D 0D xx xx xx xx   lea rcx, [stfWorldMap_FastTravel_Prohibition2]
//   C5 F8 77               vzeroupper              ; only at one of the two
//   E8 xx xx xx xx         call IsStoryFlagSet     ; <- replaced with: B0 01 90 90 90   mov al, 1
//   84 C0                  test al, al
//   0F 85 xx xx xx xx      jne forbidden
//
// so they always see the flag as set and take the game's own "fast travel is forbidden" path.
//
// The prompt reads the flag through another function, then passes the button prompts the travel choices this icon
// offers, or none when the flag is set:
//
//   48 8B 15 xx xx xx xx   mov rdx, [stfWorldMap_FastTravel_Prohibition2]
//   48 8D 8D xx xx xx xx   lea rcx, [rbp + ...]
//   E8 xx xx xx xx         call ...
//   ...
//   8A 54 24 xx            mov dl, [rsp + choices] ; flag not set  <- replaced with: B2 00 90 90   mov dl, 0
//   ...
//   74 xx                  je <the mov above>      ; taken when the flag is not set
//   41 8A D7               mov dl, r15b            ; flag set: no choices
//
// so it is always passed no choices, and shows no "Fast Travel" prompt.
//
// The flag itself is never set, so nothing reaches the save, and nothing else that reads it changes. Cutscenes and
// travel between regions do not go through the map, so they are unaffected.
//
// The flag's address comes from the game's own code: static initializers register it by name,
//
//   48 8D 15 xx xx xx xx   lea rdx, ["stfWorldMap_FastTravel_Prohibition2"]
//   48 8D 0D xx xx xx xx   lea rcx, [flag]
//
// so the mod needs no addresses. (There are two such variables; the other one is read by Gold Saucer NPC code, which
// matches none of the patterns above and is left alone.) Unless all three places are found exactly once, the mod
// changes nothing.
//
// Built without the Windows SDK or a C runtime, so the few Windows functions used are declared here.

using u8 = unsigned char;
using u16 = unsigned short;
using u32 = unsigned int;
using i32 = int;
using u64 = unsigned long long;

extern "C"
{
__declspec(dllimport) int CloseHandle(void* handle);
__declspec(dllimport) void* CreateFileW(const wchar_t* path, u32 access, u32 share, void* security, u32 disposition,
                                        u32 flags, void* template_file);
__declspec(dllimport) int FlushInstructionCache(void* process, const void* address, u64 size);
__declspec(dllimport) void* GetCurrentProcess();
__declspec(dllimport) u32 GetModuleFileNameW(void* module, wchar_t* path, u32 size);
__declspec(dllimport) void* GetModuleHandleW(const wchar_t* name);
__declspec(dllimport) int VirtualProtect(void* address, u64 size, u32 protect, u32* old_protect);
__declspec(dllimport) int WriteFile(void* file, const void* data, u32 size, u32* written, void* overlapped);
}

namespace
{
constexpr u32 kPageExecuteReadWrite = 0x40;
constexpr u32 kGenericWrite = 0x40000000;
constexpr u32 kShareRead = 1;
constexpr u32 kCreateAlways = 2;
constexpr u32 kCallSites = 2;
constexpr u32 kPrompt = 0x100; // how far after the prompt's flag read its "mov dl" and "je" may be

const char kFlagName[] = "stfWorldMap_FastTravel_Prohibition2";
const u8 kCallPatched[5] = {0xB0, 0x01, 0x90, 0x90, 0x90}; // mov al, 1; nop; nop; nop
const u8 kPromptPatched[4] = {0xB2, 0x00, 0x90, 0x90};      // mov dl, 0; nop; nop

void* g_this_dll = nullptr;

template <typename T>
T read(const u8* address)
{
    return *reinterpret_cast<const __unaligned T*>(address);
}

struct Section
{
    u8* begin = nullptr;
    u32 size = 0;
};

// A section of the game exe, from its PE headers.
Section find_section(u8* image, const char (&name)[8])
{
    if (!image || read<u16>(image) != 0x5A4D) return {}; // "MZ"
    const u8* nt = image + read<u32>(image + 0x3C);
    if (read<u32>(nt) != 0x4550) return {}; // "PE"

    const u16 section_count = read<u16>(nt + 6);
    const u8* section = nt + 24 + read<u16>(nt + 20);
    for (u16 i = 0; i < section_count; ++i, section += 40)
    {
        bool same = true;
        for (int c = 0; c < 8; ++c) same = same && section[c] == static_cast<u8>(name[c]);
        if (same) return {image + read<u32>(section + 12), read<u32>(section + 8)};
    }
    return {};
}

// The target of the rip-relative operand whose 4 bytes start at disp, in an instruction that ends at end.
const u8* rip_target(const u8* disp, const u8* end)
{
    return end + read<i32>(disp);
}

// Replaces NoFastTravelMenu.log in the mod's folder: <mod>\dlls\main.dll -> <mod>\NoFastTravelMenu.log
void write_log(const char* message, const u32* addresses = nullptr, u32 address_count = 0)
{
    constexpr u32 kMaxPath = 1000;
    static const wchar_t kLogName[] = L"NoFastTravelMenu.log";
    wchar_t path[kMaxPath + sizeof(kLogName) / sizeof(wchar_t)];

    u32 length = GetModuleFileNameW(g_this_dll, path, kMaxPath);
    if (length == 0 || length >= kMaxPath) return;
    for (int separators = 0; length > 0; --length)
    {
        if (path[length - 1] == L'\\' && ++separators == 2) break;
    }
    if (length == 0) return;
    for (u32 i = 0; i < sizeof(kLogName) / sizeof(wchar_t); ++i) path[length + i] = kLogName[i];

    char text[384];
    u32 size = 0;
    auto append = [&](const char* s) { while (*s && size < sizeof(text)) text[size++] = *s++; };
    append("No Fast Travel Menu 1.1.0: ");
    append(message);
    for (u32 a = 0; a < address_count; ++a)
    {
        append(a == 0 ? " (ff7rebirth_.exe+0x" : ", +0x");
        char digit[2] = {'0', '\0'};
        for (int shift = 28; shift >= 0; shift -= 4)
        {
            if ((addresses[a] >> shift) == 0) continue; // no leading zeros
            digit[0] = "0123456789ABCDEF"[(addresses[a] >> shift) & 0xF];
            append(digit);
        }
        if (a + 1 == address_count) append(")");
    }
    append("\r\n");

    void* file = CreateFileW(path, kGenericWrite, kShareRead, nullptr, kCreateAlways, 0, nullptr);
    if (file == reinterpret_cast<void*>(~0ull)) return;
    u32 written;
    WriteFile(file, text, size, &written, nullptr);
    CloseHandle(file);
}

// The flag's name in .rdata, as a whole string.
const u8* find_flag_name(Section rdata)
{
    constexpr u32 kLength = sizeof(kFlagName); // with the terminator
    if (rdata.size < kLength + 1) return nullptr;
    const u8* found = nullptr;
    for (const u8 *p = rdata.begin + 1, *last = rdata.begin + rdata.size - kLength; p <= last; ++p)
    {
        if (p[-1] != 0) continue;
        u32 i = 0;
        while (i < kLength && p[i] == static_cast<u8>(kFlagName[i])) ++i;
        if (i < kLength) continue;
        if (found) return nullptr;
        found = p;
    }
    return found;
}

// The flag, from the initializers that register it under that name. The game registers it more than once, each time
// into its own variable; any of them may be the one the map reads.
constexpr u32 kMaxFlags = 8;

u32 find_flags(Section code, const u8* name, const u8* (&flags)[kMaxFlags])
{
    u32 count = 0;
    for (const u8 *p = code.begin, *last = code.begin + code.size - 14; p <= last; ++p)
    {
        if (!(p[0] == 0x48 && p[1] == 0x8D && p[2] == 0x15 && rip_target(p + 3, p + 7) == name)) continue;
        if (!(p[7] == 0x48 && p[8] == 0x8D && p[9] == 0x0D)) continue;
        if (count == kMaxFlags) return 0;
        flags[count++] = rip_target(p + 10, p + 14);
    }
    return count;
}

bool same(const u8* p, const u8* bytes, u32 size)
{
    for (u32 i = 0; i < size; ++i)
        if (p[i] != bytes[i]) return false;
    return true;
}

bool is_flag(const u8* p, const u8* const* flags, u32 flag_count)
{
    for (u32 i = 0; i < flag_count; ++i)
        if (p == flags[i]) return true;
    return false;
}

// The call (or its replacement) in "lea rcx, [flag]; [vzeroupper;] call ...; test al, al; jne ..." at p.
u8* flag_check_call(u8* p, const u8* const* flags, u32 flag_count)
{
    if (!(p[0] == 0x48 && p[1] == 0x8D && p[2] == 0x0D && is_flag(rip_target(p + 3, p + 7), flags, flag_count)))
        return nullptr;
    u8* call = p + 7;
    if (call[0] == 0xC5 && call[1] == 0xF8 && call[2] == 0x77) call += 3; // vzeroupper
    if (call[0] != 0xE8 && !same(call, kCallPatched, 5)) return nullptr;
    if (!(call[5] == 0x84 && call[6] == 0xC0 && call[7] == 0x0F && call[8] == 0x85)) return nullptr;
    return call;
}

// The prompt's "mov dl, [rsp + choices]" (or its replacement), if p starts its flag read: "mov rdx, [flag];
// lea rcx, [rbp + ...]; call ...", followed by a short je to that mov, itself followed by "mov dl, r15b".
u8* prompt_choices(u8* p, const u8* const* flags, u32 flag_count)
{
    if (!(p[0] == 0x48 && p[1] == 0x8B && p[2] == 0x15 && is_flag(rip_target(p + 3, p + 7), flags, flag_count)))
        return nullptr;
    if (!(p[7] == 0x48 && p[8] == 0x8D && p[9] == 0x8D && p[14] == 0xE8)) return nullptr;
    u8* found = nullptr;
    for (u8* je = p + 19; je < p + kPrompt; ++je)
    {
        if (!(je[0] == 0x74 && je[2] == 0x41 && je[3] == 0x8A && je[4] == 0xD7)) continue;
        u8* mov = je + 2 + static_cast<signed char>(je[1]);
        if (mov < p + 19 || mov >= p + kPrompt) continue;
        if (!((mov[0] == 0x8A && mov[1] == 0x54 && mov[2] == 0x24) || same(mov, kPromptPatched, 4))) continue;
        if (found) return nullptr;
        found = mov;
    }
    return found;
}

struct Patch
{
    u8* at;
    const u8* bytes;
    u32 size;
};

void forbid_fast_travel()
{
    u8* image = static_cast<u8*>(GetModuleHandleW(nullptr));
    const Section code = find_section(image, ".text\0\0");
    const Section rdata = find_section(image, ".rdata\0");
    if (code.size < kPrompt + 64 || !rdata.size)
    {
        write_log("nothing changed: could not read the game's code.");
        return;
    }

    const u8* name = find_flag_name(rdata);
    const u8* flags[kMaxFlags];
    const u32 flag_count = name ? find_flags(code, name, flags) : 0;
    if (!flag_count)
    {
        write_log("nothing changed: the fast travel prohibition flag was not found. Unsupported game version?");
        return;
    }

    constexpr u32 kPatches = kCallSites + 1;
    Patch patches[kPatches];
    u32 calls = 0, prompts = 0;
    for (u8 *p = code.begin, *last = code.begin + code.size - kPrompt - 8; p <= last; ++p)
    {
        if (u8* call = flag_check_call(p, flags, flag_count))
        {
            if (calls == kCallSites)
            {
                write_log("nothing changed: the flag is checked in more places than expected. Unsupported game version?");
                return;
            }
            patches[calls++] = {call, kCallPatched, 5};
        }
        else if (u8* mov = prompt_choices(p, flags, flag_count))
        {
            if (prompts++)
            {
                write_log("nothing changed: the fast travel prompt was found more than once. Unsupported game version?");
                return;
            }
            patches[kCallSites] = {mov, kPromptPatched, 4};
        }
    }
    if (calls != kCallSites)
    {
        write_log("nothing changed: the flag is checked in fewer places than expected. Unsupported game version?");
        return;
    }
    if (!prompts)
    {
        write_log("nothing changed: the fast travel prompt was not found. Unsupported game version?");
        return;
    }

    // Both checks must call the same function, unless one is already replaced.
    const u8* callee = nullptr;
    for (u32 i = 0; i < kCallSites; ++i)
    {
        const u8* call = patches[i].at;
        if (call[0] != 0xE8) continue;
        const u8* target = rip_target(call + 1, call + 5);
        if (callee && callee != target)
        {
            write_log("nothing changed: the two flag checks call different functions. Unsupported game version?");
            return;
        }
        callee = target;
    }

    u32 rvas[kPatches];
    u32 already = 0;
    for (u32 i = 0; i < kPatches; ++i)
    {
        rvas[i] = static_cast<u32>(patches[i].at - image);
        already += same(patches[i].at, patches[i].bytes, patches[i].size);
    }
    if (already == kPatches)
    {
        write_log("fast travel was already taken out of the map (the mod was started twice).", rvas, kPatches);
        return;
    }

    for (const Patch& patch : patches)
    {
        u32 old_protect;
        if (!VirtualProtect(patch.at, patch.size, kPageExecuteReadWrite, &old_protect))
        {
            write_log("Windows refused to make the code writable; the map may be only partly changed.", rvas, kPatches);
            return;
        }
        for (u32 i = 0; i < patch.size; ++i) patch.at[i] = patch.bytes[i];
        VirtualProtect(patch.at, patch.size, old_protect, &old_protect);
        FlushInstructionCache(GetCurrentProcess(), patch.at, patch.size);
    }
    write_log("fast travel is taken out of the map.", rvas, kPatches);
}
} // namespace

// UE4SS calls this once when it starts the mod. It normally returns a mod object; UE4SS 3.0.1 skips all further calls
// into a mod that returns null, and this one has nothing more to do.
extern "C" __declspec(dllexport) void* start_mod()
{
    forbid_fast_travel();
    return nullptr;
}

// UE4SS does not load a mod without this export.
extern "C" __declspec(dllexport) void uninstall_mod(void*) {}

extern "C" int DllMain(void* module, u32 reason, void*)
{
    if (reason == 1) g_this_dll = module; // DLL_PROCESS_ATTACH
    return 1;
}
