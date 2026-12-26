// XSharper - DashLaunch plugin for RGH/JTAG Xbox 360 (dashboard 17559)
// Sharpens (AMD FidelityFX RCAS or our XSharp) and/or anti-aliases (FXAA Console) the game's
// final image on the GPU, right before it is shown. Best with 720p output:
// the TV does the upscaling.
// Authors: bobber360 & Claude
//
// Settings: Guide > first tab > XSharper (under Open Tray; hud.xex 17559
// only): AA OFF/FXAA/XEdge, Sharpen OFF/12/25/37/50%, Refine OFF/ON, Type RCAS/XSharp
// and, in GTA IV only, FPS CAP OFF/30 and CORES OFF/ON as rows in the same
// panel; A steps a value, B goes back.
// Type: RCAS (FSR 1's sharpener) or XSharp (our own, for 720p on a 1080p TV).
// Refine: RCAS = its denoise mode; XSharp = also smooths flat, grainy areas.
// FPS CAP: deadline based limiter, waits right before the frame is handed over
// (see "FPS cap" below). Not a vsync lock; below 30 fps it does nothing.
// All saved per game in Hdd:\XSharper.ini and applied at start.
// It pauses while the Guide or another system UI is open (XN_SYS_UI): then
// the system presents its own frames, and sharpening those garbled them.
// XN_SYS_UI arrives a few frames late, so it also runs only once the front
// buffer has kept the same size for STABLE_FRAMES frames: the Guide's first
// frames (other size, e.g. 852x480) are left alone.
//
// How it works
//   - Inline hook on the kernel's VdSwap (works next to plugins that
//     hook the game's VdSwap import and then call the kernel VdSwap).
//   - After the game's frame is done (fence + wait), our own command list
//     reads the front buffer as a texture, runs our pixel shader over it
//     into EDRAM and resolves the result back over the front buffer.
//   - Every GPU register and constant we change is read first (REG_TO_MEM)
//     and written back by a second command list, so the game's state survives.
//
// Found by testing on real hardware
//   - A nested indirect buffer hangs the GPU (the VdSwap area already runs as
//     one), so the restore is a second top-level IB placed after ours.
//   - Setting pixel shader constant c0 (ALU constant 256) at runtime hangs the
//     GPU. The literal constants (c252-c255) are fine. So the shader has
//     no runtime constants: one compiled shader per level, and neighbours are
//     read with the fetch's own texel offsets.
//   - SQ_INTERPOLATOR_CNTL ParamShade must be 1 (0 = flat interpolation).
//   - The front buffer's bytes are X,R,G,B: the texture swizzle gives the
//     shader real R,G,B, and the shader writes them back in that byte order.
//
// Shaders: shaders\*.hlsl, compiled by shaders.bat into shaders\*.h (XDK fxc).

#include <xtl.h>
#include <d3d9gpu.h>
#include <stdio.h>
#include <stdarg.h>

#include "xsharper_icon.h"
#include "shaders\fullscreen_vs.h"
#include "shaders\fxaa_ps.h"
#include "shaders\rcas1_ps.h"
#include "shaders\rcas2_ps.h"
#include "shaders\rcas3_ps.h"
#include "shaders\rcas4_ps.h"
#include "shaders\rcas1n_ps.h"
#include "shaders\rcas2n_ps.h"
#include "shaders\rcas3n_ps.h"
#include "shaders\rcas4n_ps.h"
#include "shaders\rcas1f_ps.h"
#include "shaders\rcas2f_ps.h"
#include "shaders\rcas3f_ps.h"
#include "shaders\rcas4f_ps.h"
#include "shaders\rcas1nf_ps.h"
#include "shaders\rcas2nf_ps.h"
#include "shaders\rcas3nf_ps.h"
#include "shaders\rcas4nf_ps.h"
#include "shaders\xedge_ps.h"
#include "shaders\xs1e_ps.h"
#include "shaders\xs2e_ps.h"
#include "shaders\xs3e_ps.h"
#include "shaders\xs4e_ps.h"
#include "shaders\xs1ne_ps.h"
#include "shaders\xs2ne_ps.h"
#include "shaders\xs3ne_ps.h"
#include "shaders\xs4ne_ps.h"
#include "shaders\rcas1e_ps.h"
#include "shaders\rcas2e_ps.h"
#include "shaders\rcas3e_ps.h"
#include "shaders\rcas4e_ps.h"
#include "shaders\rcas1ne_ps.h"
#include "shaders\rcas2ne_ps.h"
#include "shaders\rcas3ne_ps.h"
#include "shaders\rcas4ne_ps.h"
#include "shaders\xs1_ps.h"
#include "shaders\xs2_ps.h"
#include "shaders\xs3_ps.h"
#include "shaders\xs4_ps.h"
#include "shaders\xs1n_ps.h"
#include "shaders\xs2n_ps.h"
#include "shaders\xs3n_ps.h"
#include "shaders\xs4n_ps.h"
#include "shaders\xs1f_ps.h"
#include "shaders\xs2f_ps.h"
#include "shaders\xs3f_ps.h"
#include "shaders\xs4f_ps.h"
#include "shaders\xs1nf_ps.h"
#include "shaders\xs2nf_ps.h"
#include "shaders\xs3nf_ps.h"
#include "shaders\xs4nf_ps.h"

// ---------------------------------------------------------------------------
// Ordinals
// ---------------------------------------------------------------------------
#define ORD_EXCREATETHREAD        13     // xboxkrnl.exe
#define ORD_OBCREATESYMBOLICLINK  259    // xboxkrnl.exe
#define ORD_VDSWAP                603    // xboxkrnl.exe
#define ORD_KESETAFFINITYTHREAD   151    // xboxkrnl.exe KeSetAffinityThread
#define ORD_OBDEREFERENCEOBJECT   261    // xboxkrnl.exe ObDereferenceObject
#define ORD_OBLOOKUPANYTHREAD     266    // xboxkrnl.exe ObLookupAnyThreadByThreadId
#define ORD_KEDELAYEXECUTION      90     // xboxkrnl.exe KeDelayExecutionThread
#define ORD_XAMGETCURRENTTITLEID  463    // xam.xex

// ---------------------------------------------------------------------------
// Config
// ---------------------------------------------------------------------------
#define CAS_LOG             1          // Hdd:\XSharper.log (monitor thread only)
#define LOG_PATH            "Hdd:\\XSharper.log"
#define INI_PATH            "Hdd:\\XSharper.ini"
#define LOG_MAX_BYTES       (1024 * 1024)   // per boot
#define LOG_KEEP_BYTES      (256 * 1024)    // older boots kept below this size

#define POLL_INTERVAL_MS    50
#define MAX_TITLES          256
#define LEVEL_COUNT         5          // 0 = off, 1..4 = sharpness 12/25/37/50 %
#define FXAA_COUNT          3          // anti-aliasing: 0 = off, 1 = FXAA, 2 = XEdge
#define TYPE_COUNT          2          // sharpener: 0 = RCAS, 1 = XSharp

#define GTA4_TITLE          0x545407F2 // FPS CAP and CORES are only for GTA IV
#define CAP_FPS             30         // the FPS cap's value (0 = off is the default)
#define CAP_PERIOD          (g_CapFreq * 1001 / 30000)   // 29.97: half of the 59.94 Hz output
#define CAP_FIRST_SWAPS     300        // swaps of a game before the cap may start
#define CAP_MAX_WAIT_US     34000      // no single wait is longer
#define CAP_SPIN_US         1500       // the end of a wait is spun, the rest slept

#define STABLE_FRAMES       30         // same front buffer size this long before the pass runs

static const PCWSTR g_LevelText[LEVEL_COUNT] = { L"OFF", L"12%", L"25%", L"37%", L"50%" };

// ---------------------------------------------------------------------------
// Kernel imports (XDK)
// ---------------------------------------------------------------------------
extern "C" {
    LONG XexGetModuleHandle(PCSTR moduleName, PHANDLE hModule);
    LONG XexGetProcedureAddress(HANDLE hModule, DWORD ordinal, PVOID* address);
    VOID XapiThreadStartup();
}
#define CAS_SUCCESS(s) ((LONG)(s) >= 0)

typedef LONG  (*KESETAFFINITY_FN)(BYTE* thread, DWORD mask, DWORD* previousMask);
typedef LONG  (*OBLOOKUPTHREAD_FN)(DWORD threadId, BYTE** thread);
typedef VOID  (*OBDEREFERENCE_FN)(PVOID object);
typedef LONG  (*KEDELAY_FN)(DWORD waitMode, DWORD alertable, LONGLONG* interval);
typedef VOID  (*VDSWAP_FN)(DWORD, DWORD, DWORD, DWORD, DWORD,
                           DWORD, DWORD, DWORD, DWORD, DWORD);
typedef DWORD (*XAMGETCURRENTTITLEID_FN)(VOID);
typedef LONG  (*EXCREATETHREAD_FN)(PHANDLE handle, DWORD stackSize, LPDWORD threadId,
                                   PVOID apiThreadStartup, LPTHREAD_START_ROUTINE start,
                                   PVOID context, DWORD flags);

typedef struct _CAS_STRING {
    USHORT Length;
    USHORT MaximumLength;
    PCHAR  Buffer;
} CAS_STRING;
typedef LONG (*OBCREATESYMBOLICLINK_FN)(CAS_STRING* link, CAS_STRING* device);

typedef struct _CAS_SURFACE {
    DWORD Address;
    DWORD Width;
    DWORD Height;
    DWORD Pitch;       // pixels
    DWORD Format;
    BOOL  Tiled;
} CAS_SURFACE;

typedef struct _CAS_TITLE {
    DWORD TitleId;
    DWORD Level;
    DWORD Refined;     // 1 = refined
    DWORD Fxaa;        // anti-aliasing, see FXAA_COUNT
    DWORD Type;        // sharpener, see TYPE_COUNT
    DWORD Cap;         // FPS cap: 0 = off or CAP_FPS
    DWORD Cores;       // GTA IV: 1 = helper threads moved
} CAS_TITLE;

// ---------------------------------------------------------------------------
// State
// ---------------------------------------------------------------------------
static VDSWAP_FN               g_OrigVdSwap  = NULL;   // trampoline
static XAMGETCURRENTTITLEID_FN g_GetTitleId  = NULL;

static volatile BOOL  g_Running      = TRUE;
static volatile BOOL  g_IsGame       = FALSE;
static volatile DWORD g_Level        = 0;      // current game's level (0-4)
static volatile DWORD g_Refined      = 0;      // 1 = refined
static volatile DWORD g_Fxaa         = 0;      // anti-aliasing, see FXAA_COUNT
static volatile DWORD g_Type         = 0;      // sharpener, see TYPE_COUNT

static volatile DWORD g_FpsCap       = 0;      // 0 = off or CAP_FPS
static volatile DWORD g_Cores        = 0;      // GTA IV: 1 = helper threads moved
static volatile BOOL  g_CoresFailed  = FALSE;
static volatile BOOL  g_Gta4         = FALSE;  // GTA IV runs: CORES and FPS CAP are only for it

static volatile BOOL  g_UiActive     = FALSE;  // Guide / system UI open: the pass is paused

static CAS_TITLE      g_Titles[MAX_TITLES];    // monitor thread only
static DWORD          g_TitleCount   = 0;

// ---------------------------------------------------------------------------
// Helpers
// ---------------------------------------------------------------------------
static PVOID ResolveFunction(PCSTR moduleName, DWORD ordinal)
{
    HANDLE hMod = NULL;
    PVOID  addr = NULL;
    if (CAS_SUCCESS(XexGetModuleHandle(moduleName, &hMod)) && hMod)
        XexGetProcedureAddress(hMod, ordinal, &addr);
    return addr;
}

// Not games: system titles (0xFFFE....) and the homebrew dashboards Aurora
// (F5D10000) and FreeStyle (F5D20000), which start at boot: a bug in the
// game-only code then cannot crash every boot (it did once).
static BOOL IsGameTitle(DWORD titleId)
{
    return titleId != 0 && titleId < 0xFFFE0000 &&
           titleId != 0xF5D10000 && titleId != 0xF5D20000;
}

static VOID FlushRange(PVOID start, PVOID end)
{
    BYTE* p = (BYTE*)((DWORD)start & ~0x7F);
    for (; p < (BYTE*)end; p += 128)
        __dcbst(0, p);
    __sync();
}

// icbi on one 128-byte line (r3)
static __declspec(naked) VOID IcbiLine(PVOID line)
{
    __asm
    {
        icbi r0, r3
        blr
    }
}

// Code just written: to memory (dcbst), then drop the stale copy from the
// instruction cache (icbi). Without the icbi the CPU kept running the old
// bytes of the trampoline when its cache line was already loaded (code next
// to it had run): game start crashed in some builds, depending on layout.
static VOID FlushCode(PVOID addr, DWORD size)
{
    FlushRange(addr, (BYTE*)addr + size);
    BYTE* p = (BYTE*)((DWORD)addr & ~0x7F);
    for (; p < (BYTE*)addr + size; p += 128)
        IcbiLine(p);
    __sync();
    __emit(0x4C00012C);   // isync
}

static DWORD FloatBits(float f)
{
    union { float f; DWORD d; } u;
    u.f = f;
    return u.d;
}

static VOID EnsureHddLink()
{
    OBCREATESYMBOLICLINK_FN pLink =
        (OBCREATESYMBOLICLINK_FN)ResolveFunction("xboxkrnl.exe", ORD_OBCREATESYMBOLICLINK);
    if (!pLink)
        return;
    static char linkName[]   = "\\System??\\Hdd:";
    static char deviceName[] = "\\Device\\Harddisk0\\Partition1";
    CAS_STRING link   = { (USHORT)strlen(linkName),   (USHORT)sizeof(linkName),   linkName };
    CAS_STRING device = { (USHORT)strlen(deviceName), (USHORT)sizeof(deviceName), deviceName };
    pLink(&link, &device);
}

static HANDLE OpenHddFile(PCSTR path, DWORD access, DWORD disposition)
{
    HANDLE h = CreateFileA(path, access, FILE_SHARE_READ, NULL, disposition,
                           FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE)
    {
        EnsureHddLink();
        h = CreateFileA(path, access, FILE_SHARE_READ, NULL, disposition,
                        FILE_ATTRIBUTE_NORMAL, NULL);
    }
    return h;
}

// ---------------------------------------------------------------------------
// Log (monitor thread + the Guide hook, under g_LogLock). Lines are buffered in memory and written by
// FlushLog() once the HDD is reachable, so nothing is lost at early boot.
// The file is appended across boots (a hang's log survives the reboot).
// ---------------------------------------------------------------------------
#if CAS_LOG
#define LOG_BUFFER_BYTES 8192
static CRITICAL_SECTION g_LogLock;
static char  g_LogBuf[LOG_BUFFER_BYTES];
static char  g_LogOut[LOG_BUFFER_BYTES];     // FlushLog's copy: no file I/O under the lock
static DWORD g_LogLen     = 0;
static DWORD g_LogDropped = 0;
static BOOL  g_LogFresh   = TRUE;
static DWORD g_LogWritten = 0;

static VOID Log(const char* fmt, ...)
{
    char line[256];
    DWORD t = GetTickCount();
    int n = sprintf_s(line, sizeof(line), "%7u.%03u ", t / 1000, t % 1000);
    va_list args;
    va_start(args, fmt);
    _vsnprintf_s(line + n, sizeof(line) - n, _TRUNCATE, fmt, args);
    va_end(args);
    strcat_s(line, sizeof(line), "\r\n");

    DWORD len = (DWORD)strlen(line);
    EnterCriticalSection(&g_LogLock);
    if (g_LogLen + len > LOG_BUFFER_BYTES)
        g_LogDropped++;
    else
    {
        memcpy(g_LogBuf + g_LogLen, line, len);
        g_LogLen += len;
    }
    LeaveCriticalSection(&g_LogLock);
}

static VOID FlushLog()
{
    if (g_LogLen == 0 && g_LogDropped == 0)
        return;
    if (g_LogWritten >= LOG_MAX_BYTES)
    {
        EnterCriticalSection(&g_LogLock);
        g_LogLen = 0;
        LeaveCriticalSection(&g_LogLock);
        return;
    }
    HANDLE h = OpenHddFile(LOG_PATH, GENERIC_WRITE, OPEN_ALWAYS);
    if (h == INVALID_HANDLE_VALUE)
        return;                                  // HDD not ready yet: keep the buffer
    if (g_LogFresh && GetFileSize(h, NULL) > LOG_KEEP_BYTES)
    {
        SetFilePointer(h, 0, NULL, FILE_BEGIN);
        SetEndOfFile(h);
    }
    g_LogFresh = FALSE;

    EnterCriticalSection(&g_LogLock);
    DWORD len     = g_LogLen;
    DWORD dropped = g_LogDropped;
    memcpy(g_LogOut, g_LogBuf, len);
    g_LogLen = 0;
    g_LogDropped = 0;
    LeaveCriticalSection(&g_LogLock);

    SetFilePointer(h, 0, NULL, FILE_END);
    DWORD written = 0;
    WriteFile(h, g_LogOut, len, &written, NULL);
    if (dropped)
    {
        char msg[64];
        int n = sprintf_s(msg, sizeof(msg), "(%u log lines dropped)\r\n", dropped);
        DWORD w2 = 0;
        WriteFile(h, msg, (DWORD)n, &w2, NULL);
        written += w2;
    }
    CloseHandle(h);
    g_LogWritten += written;
}
#else
#define Log(...)   ((void)0)
#define FlushLog() ((void)0)
#endif

// ---------------------------------------------------------------------------
// Per-game settings (Hdd:\XSharper.ini, lines "TITLEID=LEVEL,REFINED,FXAA,TYPE,FPSCAP,CORES";
// missing fields of older lines read as 0)
// ---------------------------------------------------------------------------
static VOID LoadIni()
{
    HANDLE h = OpenHddFile(INI_PATH, GENERIC_READ, OPEN_EXISTING);
    if (h == INVALID_HANDLE_VALUE)
        return;
    static char buf[8192];
    DWORD read = 0;
    ReadFile(h, buf, sizeof(buf) - 1, &read, NULL);
    CloseHandle(h);
    buf[read] = 0;

    char* p = buf;
    while (*p && g_TitleCount < MAX_TITLES)
    {
        CAS_TITLE t = { 0 };
        if (sscanf_s(p, "%8X=%u,%u,%u,%u,%u,%u", &t.TitleId, &t.Level, &t.Refined, &t.Fxaa,
                     &t.Type, &t.Cap, &t.Cores) >= 2 && t.Level < LEVEL_COUNT)
        {
            t.Refined = t.Refined != 0;
            t.Fxaa    = t.Fxaa < FXAA_COUNT ? t.Fxaa : 0;
            t.Type    = t.Type < TYPE_COUNT ? t.Type : 0;
            t.Cap     = t.Cap == CAP_FPS ? CAP_FPS : 0;
            t.Cores   = t.Cores != 0;
            g_Titles[g_TitleCount++] = t;
        }
        char* nl = strchr(p, '\n');
        if (!nl)
            break;
        p = nl + 1;
    }
    Log("ini: %u games loaded", g_TitleCount);
}

static VOID SaveIni()
{
    static char buf[MAX_TITLES * 30];       // a line is up to 21 chars + CRLF
    DWORD len = 0;
    for (DWORD i = 0; i < g_TitleCount; i++)
        len += sprintf_s(buf + len, sizeof(buf) - len, "%08X=%u,%u,%u,%u,%u,%u\r\n",
                         g_Titles[i].TitleId, g_Titles[i].Level, g_Titles[i].Refined,
                         g_Titles[i].Fxaa, g_Titles[i].Type, g_Titles[i].Cap,
                         g_Titles[i].Cores);

    HANDLE h = OpenHddFile(INI_PATH, GENERIC_WRITE, CREATE_ALWAYS);
    if (h == INVALID_HANDLE_VALUE)
    {
        Log("ini: write failed");
        return;
    }
    DWORD written = 0;
    WriteFile(h, buf, len, &written, NULL);
    CloseHandle(h);
}

// Index of the title in g_Titles, g_TitleCount if it is not there
static DWORD FindTitle(DWORD titleId)
{
    DWORD i = 0;
    while (i < g_TitleCount && g_Titles[i].TitleId != titleId)
        i++;
    return i;
}

static VOID SetSaved(const CAS_TITLE* t)
{
    DWORD i = FindTitle(t->TitleId);
    if (i == MAX_TITLES)
        return;
    if (i == g_TitleCount)
        g_TitleCount++;
    g_Titles[i] = *t;
    SaveIni();
}

// ---------------------------------------------------------------------------
// Inline hook on the kernel's VdSwap
// The first 4 instructions are moved into a trampoline (relative b/bl are
// rewritten as absolute jumps), then VdSwap's start jumps to our hook.
// If VdSwap is already inline-hooked by something else, its jump is copied
// as is, so the chain keeps working.
// ---------------------------------------------------------------------------
#define TRAMP_DWORDS 24

// Code-section space for the trampoline (data pages aren't executable).
static __declspec(naked) VOID VdSwapTrampoline()
{
    __asm
    {
        li r3, 0x4353
        nop
        nop
        nop
        nop
        nop
        nop
        nop
        nop
        nop
        nop
        nop
        nop
        nop
        nop
        nop
        nop
        nop
        nop
        nop
        nop
        nop
        nop
        blr
    }
}

// lis r11, hi / ori r11, r11, lo / mtctr r11 / bctr(l)
static int EmitAbsBranch(DWORD* out, DWORD dest, BOOL link)
{
    out[0] = 0x3D600000 | (dest >> 16);
    out[1] = 0x616B0000 | (dest & 0xFFFF);
    out[2] = 0x7D6903A6;
    out[3] = link ? 0x4E800421 : 0x4E800420;
    return 4;
}

// *orig = the trampoline that runs the original code, set BEFORE the jump
// goes in (other threads may enter the hook at once). FALSE: not hooked.
static BOOL InstallInlineHook(PCSTR name, DWORD* target, DWORD hook, PVOID trampoline,
                              PVOID volatile* orig)
{
    DWORD tmp[TRAMP_DWORDS];
    int   n = 0;

    Log("%s %08X: %08X %08X %08X %08X",
        name, (DWORD)target, target[0], target[1], target[2], target[3]);

    for (int i = 0; i < 4; i++)
    {
        DWORD ins = target[i];
        DWORD op  = ins >> 26;
        if (op == 18 && !(ins & 2))             // relative b / bl
        {
            LONG disp = (LONG)(ins & 0x03FFFFFC);
            if (disp & 0x02000000)
                disp -= 0x04000000;
            n += EmitAbsBranch(tmp + n, (DWORD)(target + i) + disp, ins & 1);
        }
        else if (op == 16 && !(ins & 2))        // relative conditional branch
        {
            Log("hook: conditional branch in prologue, not hooked");
            return FALSE;
        }
        else
        {
            tmp[n++] = ins;
        }
    }
    n += EmitAbsBranch(tmp + n, (DWORD)(target + 4), FALSE);
    if (n > TRAMP_DWORDS)
        return FALSE;

    DWORD* stub = (DWORD*)trampoline;
    memcpy(stub, tmp, n * sizeof(DWORD));
    FlushCode(stub, n * sizeof(DWORD));
    *orig = stub;
    __lwsync();

    // shortcut: the 4 words are not replaced atomically; a thread entering
    // VdSwap during the ~50 ns copy would crash (about 1 in 10^5 boots).
    // Upgrade if unexplained boot hangs show up: stop the other threads first.
    DWORD jump[4];
    EmitAbsBranch(jump, hook, FALSE);
    memcpy(target, jump, sizeof(jump));
    FlushCode(target, sizeof(jump));
    return TRUE;
}

// ---------------------------------------------------------------------------
// Front buffer (from the VdSwap arguments)
// ---------------------------------------------------------------------------
static BOOL Is32bppFormat(DWORD fmt)
{
    return fmt == 6 || fmt == 7 || fmt == 50 || fmt == 54;
}

static BOOL ReadSurface(DWORD fetchPtr, DWORD fbPtr, DWORD fmtPtr,
                        DWORD widthPtr, DWORD heightPtr, CAS_SURFACE* s)
{
    ZeroMemory(s, sizeof(*s));
    if (!fetchPtr || !fbPtr || !fmtPtr || !widthPtr || !heightPtr)
        return FALSE;

    const DWORD* fetch = (const DWORD*)fetchPtr;
    s->Address = *(DWORD*)fbPtr;
    s->Format  = *(DWORD*)fmtPtr;
    s->Width   = *(DWORD*)widthPtr;
    s->Height  = *(DWORD*)heightPtr;
    s->Tiled   = (fetch[0] >> 31) & 1;
    s->Pitch   = ((fetch[0] >> 22) & 0x1FF) * 32;

    if (!Is32bppFormat(s->Format))
    {
        DWORD fetchFmt = fetch[1] & 0x3F;
        if (Is32bppFormat(fetchFmt))
            s->Format = fetchFmt;
    }
    if (s->Pitch == 0)
        s->Pitch = (s->Width + 31) & ~31;

    if (s->Address < 0x80000000)
        return FALSE;
    if (s->Width < 320 || s->Width > 4096 || s->Height < 240 || s->Height > 4096)
        return FALSE;
    if (s->Pitch < s->Width || s->Pitch > 4096)
        return FALSE;
    return Is32bppFormat(s->Format);
}

// ---------------------------------------------------------------------------
// GPU memory and command packets
// ---------------------------------------------------------------------------
#define PKT3(op, n)          (0xC0000000 | ((DWORD)((n) - 1) << 16) | ((op) << 8))
#define PM4_NOP              GPUCOMMANDOP_NOP
#define PM4_WAIT_REG_MEM     GPUCOMMANDOP_WAIT_REG_MEM
#define PM4_MEM_WRITE        GPUCOMMANDOP_MEM_WRITE
#define PM4_INDIRECT_BUFFER  GPUCOMMANDOP_INDIRECT_BUFFER
#define PM4_EVENT_WRITE_SHD  GPUCOMMANDOP_EVENT_WRITE_SHADER
#define PM4_DRAW             GPUCOMMANDOP_DRAW
#define PM4_LOAD_SHADER      GPUCOMMANDOP_LOAD_SHADER
#define PM4_SET_CONSTANT     GPUCOMMANDOP_SET_CONSTANT
#define PM4_REG_TO_MEM       GPUCOMMANDOP_REG_TO_MEM
#define PM4_WAIT_FOR_IDLE    GPUCOMMANDOP_WAIT_FOR_IDLE
#define EVENT_PS_DONE_TS     GPUINITIATOR_PS_DONE_WRITE_BACK
#define ENDIAN_8IN32         GPUENDIAN_8IN32

#define SWAP_AREA_DWORDS     64           // VdSwap's packet area in the ring
#define GPU_MEM_BYTES        0x40000      // 256 KB physical (51 shaders)
#define GPU_SLOTS            8            // per-frame command lists in flight
#define GPU_SLOT_DWORDS      2048         // main IB + restore IB
#define GPU_RESTORE_OFFSET   1280         // dwords into a slot: restore IB (max 170 regs x 3)
#define GPU_SLOTS_OFFSET     0x100        // dwords; the fence is at 0
#define GPU_SHADER_OFFSET    0x10400      // bytes, after the 8 slots; shader microcode, 32-byte aligned
#define GPU_SHADER_BYTES     (GPU_MEM_BYTES - GPU_SHADER_OFFSET)

static DWORD* g_GpuMem   = NULL;
static DWORD  g_GpuPhys  = 0;
static DWORD  g_GpuFrame = 0;             // hook thread only
static DWORD  g_GpuSlot  = 0;             // hook thread only

static DWORD VirtToPhys(DWORD virt)
{
    if (virt < 0xA0000000)
        return 0;
    return (virt & 0x1FFFFFFF) + (virt >= 0xE0000000 ? 0x1000 : 0);
}

// ---------------------------------------------------------------------------
// Shaders (fxc output copied into physical memory once)
// fxc's shaders\*.h is an XDK shader container:
//   dword 0      0x102A1100 (pixel) / 0x102A1101 (vertex)
//   dword 1      byte offset of the physical part
//   dword 2      size of the physical part
//   dword 6      byte offset of the shader info block:
//                  +0 microcode offset in the physical part, +1 its size,
//                  +2 SQ_PROGRAM_CNTL bits, +3 SQ_CONTEXT_MISC bits
// The physical part starts with the literal constants ("def c252..c255",
// 16 bytes each), followed by the microcode.
// ---------------------------------------------------------------------------
#define SHADER_MAGIC_MASK   0xFFFFFF00
#define SHADER_MAGIC        0x102A1100
#define MAX_LITERALS        16         

typedef struct _CAS_SHADER {
    DWORD Phys;                     // GPU address of the microcode
    DWORD Dwords;                   // microcode size
    DWORD LiteralFirst;             // first literal constant (e.g. 252)
    DWORD LiteralCount;             // number of float4 literals
    DWORD Literals[MAX_LITERALS * 4];
    DWORD ProgramControl;           // fxc's SQ_PROGRAM_CNTL bits for this stage
    DWORD ContextMisc;              // fxc's SQ_CONTEXT_MISC bits for this stage
} CAS_SHADER;

static BOOL       g_ShadersOk = FALSE;
static CAS_SHADER g_VsFullscreen;
static CAS_SHADER g_PsRcas[2][FXAA_COUNT][LEVEL_COUNT - 1]; // [denoise][fxaa][levels 1-4]
static CAS_SHADER g_PsXs[2][FXAA_COUNT][LEVEL_COUNT - 1];   // [refined][fxaa][levels 1-4]
static CAS_SHADER g_PsFxaa[FXAA_COUNT];                     // FXAA only (sharpen off); [0] unused

static BOOL LoadShader(const DWORD* blob, BOOL pixel, BYTE** dest, CAS_SHADER* out, PCSTR name)
{
    DWORD physOff  = blob[1];
    DWORD physSize = blob[2];
    DWORD info     = blob[6] / 4;
    if ((blob[6] & 3) || info + 4 > physOff / 4)
    {
        Log("shader %s: bad info offset %08X", name, blob[6]);
        return FALSE;
    }
    DWORD ucodeOff  = blob[info];
    DWORD ucodeSize = blob[info + 1];
    out->ProgramControl = blob[info + 2];
    out->ContextMisc    = blob[info + 3];

    if ((blob[0] & SHADER_MAGIC_MASK) != SHADER_MAGIC || (blob[0] & 1) == (DWORD)pixel ||
        (physOff & 3) || ucodeSize == 0 || (ucodeSize & 3) || (ucodeOff & 15) ||
        ucodeOff + ucodeSize != physSize || ucodeOff / 16 > MAX_LITERALS)
    {
        Log("shader %s: unexpected layout  magic %08X  phys %u+%u  ucode %u+%u",
            name, blob[0], physOff, physSize, ucodeOff, ucodeSize);
        return FALSE;
    }

    const DWORD* phys = blob + physOff / 4;
    out->LiteralCount = ucodeOff / 16;
    out->LiteralFirst = 256 - out->LiteralCount;
    memcpy(out->Literals, phys, ucodeOff);

    BYTE* end = (BYTE*)g_GpuMem + GPU_SHADER_OFFSET + GPU_SHADER_BYTES;
    if (*dest + ucodeSize > end)
    {
        Log("shader %s: no room", name);
        return FALSE;
    }
    memcpy(*dest, (const BYTE*)phys + ucodeOff, ucodeSize);
    out->Phys   = g_GpuPhys + (DWORD)(*dest - (BYTE*)g_GpuMem);
    out->Dwords = ucodeSize / 4;
    *dest += (ucodeSize + 31) & ~31;
    return TRUE;
}

static VOID GpuInit()
{
    g_GpuMem = (DWORD*)XPhysicalAlloc(GPU_MEM_BYTES, MAXULONG_PTR, 4096, PAGE_READWRITE);
    if (!g_GpuMem)
    {
        Log("gpu: XPhysicalAlloc failed");
        return;
    }
    g_GpuPhys = VirtToPhys((DWORD)g_GpuMem);
    if (!g_GpuPhys)
    {
        Log("gpu: unexpected address %08X", (DWORD)g_GpuMem);
        g_GpuMem = NULL;
        return;
    }
    ZeroMemory(g_GpuMem, GPU_MEM_BYTES);

    BYTE* dest = (BYTE*)g_GpuMem + GPU_SHADER_OFFSET;
    g_ShadersOk = LoadShader(g_FullscreenVs, FALSE, &dest, &g_VsFullscreen, "fullscreen_vs") &&
                  LoadShader(g_FxaaPs, TRUE, &dest, &g_PsFxaa[1], "fxaa_ps") &&
                  LoadShader(g_XedgePs, TRUE, &dest, &g_PsFxaa[2], "xedge_ps") &&
                  LoadShader(g_Xs1ePs, TRUE, &dest, &g_PsXs[0][2][0], "xs1e_ps") &&
                  LoadShader(g_Xs2ePs, TRUE, &dest, &g_PsXs[0][2][1], "xs2e_ps") &&
                  LoadShader(g_Xs3ePs, TRUE, &dest, &g_PsXs[0][2][2], "xs3e_ps") &&
                  LoadShader(g_Xs4ePs, TRUE, &dest, &g_PsXs[0][2][3], "xs4e_ps") &&
                  LoadShader(g_Xs1nePs, TRUE, &dest, &g_PsXs[1][2][0], "xs1ne_ps") &&
                  LoadShader(g_Xs2nePs, TRUE, &dest, &g_PsXs[1][2][1], "xs2ne_ps") &&
                  LoadShader(g_Xs3nePs, TRUE, &dest, &g_PsXs[1][2][2], "xs3ne_ps") &&
                  LoadShader(g_Xs4nePs, TRUE, &dest, &g_PsXs[1][2][3], "xs4ne_ps") &&
                  LoadShader(g_Rcas1ePs, TRUE, &dest, &g_PsRcas[0][2][0], "rcas1e_ps") &&
                  LoadShader(g_Rcas2ePs, TRUE, &dest, &g_PsRcas[0][2][1], "rcas2e_ps") &&
                  LoadShader(g_Rcas3ePs, TRUE, &dest, &g_PsRcas[0][2][2], "rcas3e_ps") &&
                  LoadShader(g_Rcas4ePs, TRUE, &dest, &g_PsRcas[0][2][3], "rcas4e_ps") &&
                  LoadShader(g_Rcas1nePs, TRUE, &dest, &g_PsRcas[1][2][0], "rcas1ne_ps") &&
                  LoadShader(g_Rcas2nePs, TRUE, &dest, &g_PsRcas[1][2][1], "rcas2ne_ps") &&
                  LoadShader(g_Rcas3nePs, TRUE, &dest, &g_PsRcas[1][2][2], "rcas3ne_ps") &&
                  LoadShader(g_Rcas4nePs, TRUE, &dest, &g_PsRcas[1][2][3], "rcas4ne_ps") &&
                  LoadShader(g_Rcas1Ps, TRUE, &dest, &g_PsRcas[0][0][0], "rcas1_ps") &&
                  LoadShader(g_Rcas2Ps, TRUE, &dest, &g_PsRcas[0][0][1], "rcas2_ps") &&
                  LoadShader(g_Rcas3Ps, TRUE, &dest, &g_PsRcas[0][0][2], "rcas3_ps") &&
                  LoadShader(g_Rcas4Ps, TRUE, &dest, &g_PsRcas[0][0][3], "rcas4_ps") &&
                  LoadShader(g_Rcas1nPs, TRUE, &dest, &g_PsRcas[1][0][0], "rcas1n_ps") &&
                  LoadShader(g_Rcas2nPs, TRUE, &dest, &g_PsRcas[1][0][1], "rcas2n_ps") &&
                  LoadShader(g_Rcas3nPs, TRUE, &dest, &g_PsRcas[1][0][2], "rcas3n_ps") &&
                  LoadShader(g_Rcas4nPs, TRUE, &dest, &g_PsRcas[1][0][3], "rcas4n_ps") &&
                  LoadShader(g_Rcas1fPs, TRUE, &dest, &g_PsRcas[0][1][0], "rcas1f_ps") &&
                  LoadShader(g_Rcas2fPs, TRUE, &dest, &g_PsRcas[0][1][1], "rcas2f_ps") &&
                  LoadShader(g_Rcas3fPs, TRUE, &dest, &g_PsRcas[0][1][2], "rcas3f_ps") &&
                  LoadShader(g_Rcas4fPs, TRUE, &dest, &g_PsRcas[0][1][3], "rcas4f_ps") &&
                  LoadShader(g_Rcas1nfPs, TRUE, &dest, &g_PsRcas[1][1][0], "rcas1nf_ps") &&
                  LoadShader(g_Rcas2nfPs, TRUE, &dest, &g_PsRcas[1][1][1], "rcas2nf_ps") &&
                  LoadShader(g_Rcas3nfPs, TRUE, &dest, &g_PsRcas[1][1][2], "rcas3nf_ps") &&
                  LoadShader(g_Rcas4nfPs, TRUE, &dest, &g_PsRcas[1][1][3], "rcas4nf_ps") &&
                  LoadShader(g_Xs1Ps, TRUE, &dest, &g_PsXs[0][0][0], "xs1_ps") &&
                  LoadShader(g_Xs2Ps, TRUE, &dest, &g_PsXs[0][0][1], "xs2_ps") &&
                  LoadShader(g_Xs3Ps, TRUE, &dest, &g_PsXs[0][0][2], "xs3_ps") &&
                  LoadShader(g_Xs4Ps, TRUE, &dest, &g_PsXs[0][0][3], "xs4_ps") &&
                  LoadShader(g_Xs1nPs, TRUE, &dest, &g_PsXs[1][0][0], "xs1n_ps") &&
                  LoadShader(g_Xs2nPs, TRUE, &dest, &g_PsXs[1][0][1], "xs2n_ps") &&
                  LoadShader(g_Xs3nPs, TRUE, &dest, &g_PsXs[1][0][2], "xs3n_ps") &&
                  LoadShader(g_Xs4nPs, TRUE, &dest, &g_PsXs[1][0][3], "xs4n_ps") &&
                  LoadShader(g_Xs1fPs, TRUE, &dest, &g_PsXs[0][1][0], "xs1f_ps") &&
                  LoadShader(g_Xs2fPs, TRUE, &dest, &g_PsXs[0][1][1], "xs2f_ps") &&
                  LoadShader(g_Xs3fPs, TRUE, &dest, &g_PsXs[0][1][2], "xs3f_ps") &&
                  LoadShader(g_Xs4fPs, TRUE, &dest, &g_PsXs[0][1][3], "xs4f_ps") &&
                  LoadShader(g_Xs1nfPs, TRUE, &dest, &g_PsXs[1][1][0], "xs1nf_ps") &&
                  LoadShader(g_Xs2nfPs, TRUE, &dest, &g_PsXs[1][1][1], "xs2nf_ps") &&
                  LoadShader(g_Xs3nfPs, TRUE, &dest, &g_PsXs[1][1][2], "xs3nf_ps") &&
                  LoadShader(g_Xs4nfPs, TRUE, &dest, &g_PsXs[1][1][3], "xs4nf_ps");

    FlushRange(g_GpuMem, (BYTE*)g_GpuMem + GPU_MEM_BYTES);
    Log("gpu: memory %08X (phys %08X), shaders %s",
        (DWORD)g_GpuMem, g_GpuPhys, g_ShadersOk ? "OK" : "FAILED - disabled");
}

// ---------------------------------------------------------------------------
// VdSwap area: our IBs go in front of the kernel's packets, so the display
// flips only after they ran. Nested IBs hang (the area already runs as an
// IB), so the restore IB is a second top-level IB after the first one.
// ---------------------------------------------------------------------------
static int ParseSwapArea(const DWORD* a, int* nopPayload)
{
    int i = 0;
    while (i < SWAP_AREA_DWORDS)
    {
        DWORD h    = a[i];
        DWORD type = h >> 30;
        int   n    = (int)((h >> 16) & 0x3FFF) + 1;
        if (type == 0)
        {
            i += 1 + n;
            continue;
        }
        if (type != 3)
            return -1;
        DWORD op = (h >> 8) & 0xFF;
        if (op == PM4_NOP)
        {
            if (i + 1 + n != SWAP_AREA_DWORDS)
                return -1;
            *nopPayload = n;
            return i;
        }
        if (op != PM4_INDIRECT_BUFFER && op != PM4_EVENT_WRITE_SHD)
            return -1;
        i += 1 + n;
    }
    return -1;
}

static BOOL GpuInsertIbs(DWORD* area, const DWORD* ibPhys, const int* ibLen, int count)
{
    int nopPayload = 0;
    int nop = ParseSwapArea(area, &nopPayload);
    if (nop < 0 || nopPayload < 3 * count + 1)
        return FALSE;

    DWORD tmp[SWAP_AREA_DWORDS];
    int t = 0;
    for (int k = 0; k < count; k++)
    {
        tmp[t++] = PKT3(PM4_INDIRECT_BUFFER, 2);
        tmp[t++] = ibPhys[k];
        tmp[t++] = (DWORD)ibLen[k];
    }
    memcpy(tmp + t, area, nop * sizeof(DWORD));
    tmp[nop + t] = PKT3(PM4_NOP, nopPayload - t);
    for (int i = nop + t + 1; i < SWAP_AREA_DWORDS; i++)
        tmp[i] = 0;
    memcpy(area, tmp, sizeof(tmp));
    FlushRange(area, area + SWAP_AREA_DWORDS);
    return TRUE;
}

// Waits until the game's frame is finished on the GPU.
static int EmitFrameWait(DWORD* ib, int n, DWORD frame)
{
    DWORD fence = g_GpuPhys | ENDIAN_8IN32;

    ib[n++] = PKT3(PM4_EVENT_WRITE_SHD, 3);
    ib[n++] = EVENT_PS_DONE_TS;
    ib[n++] = fence;
    ib[n++] = frame;

    ib[n++] = PKT3(PM4_WAIT_REG_MEM, 5);
    ib[n++] = 0x10 | 5;                    // memory, ">="
    ib[n++] = fence;
    ib[n++] = frame;
    ib[n++] = 0xFFFFFFFF;
    ib[n++] = 0x10;
    return n;
}

// ---------------------------------------------------------------------------
// Register helpers
// ---------------------------------------------------------------------------
// Every register the pass changes. Saved before, restored after.
static const DWORD g_SavedRegs[] = {
    GPUREG_SURFACEINFO, GPUREG_COLOR0INFO,
    GPUREG_SCREENSCISSORTL, GPUREG_SCREENSCISSORBR,
    GPUREG_WINDOWOFFSET, GPUREG_WINDOWSCISSORTL, GPUREG_WINDOWSCISSORBR,
    GPUREG_MAXVTXINDX, GPUREG_MINVTXINDX, GPUREG_INDXOFFSET, GPUREG_COLORMASK,
    GPUREG_VPORTXSCALE, GPUREG_VPORTXOFFSET, GPUREG_VPORTYSCALE,
    GPUREG_VPORTYOFFSET, GPUREG_VPORTZSCALE, GPUREG_VPORTZOFFSET,
    GPUREG_PROGRAMCONTROL, GPUREG_CONTEXTMISC, GPUREG_INTERPOLATORCONTROL,
    GPUREG_DEPTHCONTROL, GPUREG_BLENDCONTROL0, GPUREG_COLORCONTROL,
    GPUREG_HICONTROL, GPUREG_CLIPCONTROL, GPUREG_MODECONTROL, GPUREG_VTECONTROL,
    GPUREG_VTXCONTROL, GPUREG_EDRAMMODECONTROL, GPUREG_OUTPUTPATHCONTROL,
    GPUREG_AACONFIG, GPUREG_AAMASK,
    GPUREG_COPYCONTROL, GPUREG_COPYDESTBASE, GPUREG_COPYDESTPITCH, GPUREG_COPYDESTINFO,
};
#define SAVED_REG_COUNT (sizeof(g_SavedRegs) / sizeof(g_SavedRegs[0]))
#define MAX_SAVED       (SAVED_REG_COUNT + 6 + 2 * MAX_LITERALS * 4)

// Pixel shader constants follow the vertex shader's 256 (D3D's split)
#define PS_CONSTANT_BASE    GPU_D3D_PIXEL_CONSTANTF_BASE

// Texture fetch constant used by the pixel shader (sampler s0 = fetch 0)
#define PASS_FETCH_CONSTANT 0

// reg: a register (0x2000-0x3FFF), an ALU constant dword (0x4000 + c*4 + k)
// or a fetch constant dword (0x4800 + f*6 + k)
static int SetReg(DWORD* ib, int n, DWORD reg, DWORD value)
{
    ib[n++] = PKT3(PM4_SET_CONSTANT, 2);
    if (reg >= GPUREG_FETCHCONSTANTS)
        ib[n++] = (GPUCONSTANTID_FETCH << 16) | (reg - GPUREG_FETCHCONSTANTS);
    else if (reg >= GPUREG_ALUCONSTANTS)
        ib[n++] = (GPUCONSTANTID_ALU << 16) | (reg - GPUREG_ALUCONSTANTS);
    else
        ib[n++] = (GPUCONSTANTID_REGISTER << 16) | (reg - GPU_SET_CONSTANT_REGISTER_OFFSET);
    ib[n++] = value;
    return n;
}

// Adds a shader's literal constants to the list of dwords to save.
static DWORD AddLiteralRegs(DWORD* regs, DWORD count, const CAS_SHADER* sh, DWORD base)
{
    for (DWORD i = 0; i < sh->LiteralCount * 4; i++)
        regs[count++] = GPUREG_ALUCONSTANTS + (base + sh->LiteralFirst) * 4 + i;
    return count;
}

static int EmitLiterals(DWORD* ib, int n, const CAS_SHADER* sh, DWORD base)
{
    for (DWORD i = 0; i < sh->LiteralCount * 4; i++)
        n = SetReg(ib, n, GPUREG_ALUCONSTANTS + (base + sh->LiteralFirst) * 4 + i,
                   sh->Literals[i]);
    return n;
}

// Full-screen rect list: 3 vertices from the vertex index, no vertex buffer.
static int EmitDraw(DWORD* ib, int n)
{
    ib[n++] = PKT3(PM4_DRAW, 2);
    ib[n++] = 0;                                        // no viz query
    ib[n++] = GPUPRIMTYPE_RECTLIST | (GPUINDEXSELECT_AUTO << 6) | (3 << 16);
    return n;
}

// ---------------------------------------------------------------------------
// The pass: vs + ps draw into EDRAM (ps reads the front buffer through
// sampler 0), then the result is resolved over the front buffer.
// restore: this slot's restore IB; REG_TO_MEM fills in its values.
// ---------------------------------------------------------------------------
// s / fbPhys: the front buffer, read and written.
static int EmitPass(DWORD* ib, int n, DWORD* restore, int* restoreLen, DWORD restorePhys,
                    const CAS_SURFACE* s, DWORD fbPhys,
                    const CAS_SHADER* vs, const CAS_SHADER* ps)
{
    // Draw at the exact size; the resolve needs 8x8 alignment, so it copies a
    // rounded-up rect (the extra pixels land in the buffer's tile padding,
    // which is allocated but never shown).
    DWORD w = s->Width, h = s->Height;
    DWORD w8 = (w + 7) & ~7, h8 = (h + 7) & ~7;
    if ((s->Pitch & 31) || w8 > s->Pitch)
        return -1;
    DWORD fetchReg = GPUREG_FETCHCONSTANTS + PASS_FETCH_CONSTANT * 6;

    // 1) Save: fixed registers, fetch constant, both shaders' literals
    DWORD regs[MAX_SAVED];
    DWORD count = SAVED_REG_COUNT;
    memcpy(regs, g_SavedRegs, sizeof(g_SavedRegs));
    for (DWORD k = 0; k < 6; k++)
        regs[count++] = fetchReg + k;
    count = AddLiteralRegs(regs, count, vs, 0);
    count = AddLiteralRegs(regs, count, ps, PS_CONSTANT_BASE);

    int r = 0;
    for (DWORD i = 0; i < count; i++)
        r = SetReg(restore, r, regs[i], 0);
    for (DWORD i = 0; i < count; i++)
    {
        ib[n++] = PKT3(PM4_REG_TO_MEM, 2);
        ib[n++] = regs[i];
        ib[n++] = (restorePhys + (i * 3 + 2) * 4) | ENDIAN_8IN32;
    }

    // 2) The front buffer as a 2D texture. Bilinear: FXAA reads between
    //    texels; the cross taps sit exactly on texel centers, so they are exact.
    //    Swizzle: memory bytes are X,R,G,B; the shader gets .rgb = R,G,B.
    GPUTEXTURE_FETCH_CONSTANT tf;
    ZeroMemory(&tf, sizeof(tf));
    tf.Type        = GPUCONSTANTTYPE_TEXTURE;
    tf.ClampX      = GPUCLAMP_CLAMP_TO_LAST;
    tf.ClampY      = GPUCLAMP_CLAMP_TO_LAST;
    tf.ClampZ      = GPUCLAMP_CLAMP_TO_LAST;
    tf.Pitch       = s->Pitch / 32;
    tf.Tiled       = s->Tiled;
    tf.DataFormat  = s->Format;
    tf.Endian      = GPUENDIAN_8IN32;
    tf.BaseAddress = fbPhys >> GPU_TEXTURE_ADDRESS_SHIFT;
    tf.Size.TwoD.Width  = s->Width - 1;
    tf.Size.TwoD.Height = s->Height - 1;
    tf.SwizzleX    = GPUSWIZZLE_Y;
    tf.SwizzleY    = GPUSWIZZLE_Z;
    tf.SwizzleZ    = GPUSWIZZLE_W;
    tf.SwizzleW    = GPUSWIZZLE_X;
    tf.MagFilter   = GPUMINMAGFILTER_LINEAR;
    tf.MinFilter   = GPUMINMAGFILTER_LINEAR;
    tf.MipFilter   = GPUMIPFILTER_BASEMAP;
    tf.Dimension   = GPUDIMENSION_2D;

    // 3) Render state
    GPU_SURFACEINFO surf;   surf.dword = 0;  surf.SurfacePitch = (w8 + 79) / 80 * 80;   // whole 80x16 EDRAM tiles, or the right edge wraps
    GPU_COLORINFO   color;  color.dword = 0; color.ColorFormat = GPUEDRAMCOLORFORMAT_8_8_8_8;
    GPU_POINT       br;     br.dword = 0;    br.X = w8; br.Y = h8;
    GPU_BLENDCONTROL blend; blend.dword = 0;
    blend.ColorSrcBlend = GPUBLEND_ONE;  blend.ColorDestBlend = GPUBLEND_ZERO;
    blend.AlphaSrcBlend = GPUBLEND_ONE;  blend.AlphaDestBlend = GPUBLEND_ZERO;
    GPU_CLIPCONTROL clip;   clip.dword = 0;  clip.ClipDisable = 1; clip.DxClipSpaceDef = 1;
    GPU_VTECONTROL  vte;    vte.dword = 0;
    vte.VportXScaleEnable = vte.VportXOffsetEnable = 1;
    vte.VportYScaleEnable = vte.VportYOffsetEnable = 1;
    vte.VportZScaleEnable = vte.VportZOffsetEnable = 1;
    vte.VtxW0Fmt = 1;
    GPU_VTXCONTROL  vtx;    vtx.dword = 0;   vtx.PixCenter = GPUPIXCENTER_HALF;
    vtx.RoundMode = GPUROUNDMODE_ROUND; vtx.QuantMode = GPUQUANTMODE_16TH;
    GPU_EDRAMMODECONTROL edram; edram.dword = 0; edram.EdramMode = GPUEDRAMMODE_COLOR_DEPTH;

    // Register counts, exports and sample control come from fxc; we add the
    // vertex index (r0.x) and the resource bits (as the game's own shaders).
    GPU_PROGRAMCONTROL pc;
    pc.dword = (vs->ProgramControl & GPU_PROGRAMCONTROL_VS_MASK) |
               (ps->ProgramControl & GPU_PROGRAMCONTROL_PS_MASK);
    pc.VsResource  = 1;
    pc.PsResource  = 1;
    pc.GenIndexVtx = 1;
    if (pc.VsMaxReg < 3) pc.VsMaxReg = 3;      // as in the verified tests
    if (pc.PsMaxReg < 3) pc.PsMaxReg = 3;

    GPU_CONTEXTMISC misc;
    misc.dword = (vs->ContextMisc & GPU_CONTEXTMISC_VS_MASK) |
                 (ps->ContextMisc & GPU_CONTEXTMISC_PS_MASK);

    // ParamShade 1 = interpolated uv (0 is flat), SamplingPattern 1 = centers
    GPU_INTERPOLATORCONTROL interp; interp.dword = 0;
    interp.ParamShade      = 0xFFFF;
    interp.SamplingPattern = 0xFFFF;

    n = SetReg(ib, n, GPUREG_SURFACEINFO,        surf.dword);
    n = SetReg(ib, n, GPUREG_COLOR0INFO,         color.dword);
    n = SetReg(ib, n, GPUREG_SCREENSCISSORTL,    0);
    n = SetReg(ib, n, GPUREG_SCREENSCISSORBR,    br.dword);
    n = SetReg(ib, n, GPUREG_WINDOWOFFSET,       0);
    n = SetReg(ib, n, GPUREG_WINDOWSCISSORTL,    0x80000000);  // window offset off
    n = SetReg(ib, n, GPUREG_WINDOWSCISSORBR,    br.dword);
    n = SetReg(ib, n, GPUREG_MAXVTXINDX,         0x00FFFFFF);
    n = SetReg(ib, n, GPUREG_MINVTXINDX,         0);
    n = SetReg(ib, n, GPUREG_INDXOFFSET,         0);
    n = SetReg(ib, n, GPUREG_COLORMASK,          0xF);
    n = SetReg(ib, n, GPUREG_VPORTXSCALE,        FloatBits( w * 0.5f));
    n = SetReg(ib, n, GPUREG_VPORTXOFFSET,       FloatBits( w * 0.5f));
    n = SetReg(ib, n, GPUREG_VPORTYSCALE,        FloatBits(-(float)h * 0.5f));
    n = SetReg(ib, n, GPUREG_VPORTYOFFSET,       FloatBits( h * 0.5f));
    n = SetReg(ib, n, GPUREG_VPORTZSCALE,        FloatBits(1.0f));
    n = SetReg(ib, n, GPUREG_VPORTZOFFSET,       0);
    n = SetReg(ib, n, GPUREG_PROGRAMCONTROL,     pc.dword);
    n = SetReg(ib, n, GPUREG_CONTEXTMISC,        misc.dword);
    n = SetReg(ib, n, GPUREG_INTERPOLATORCONTROL, interp.dword);
    n = SetReg(ib, n, GPUREG_DEPTHCONTROL,       0);           // no Z, no stencil
    n = SetReg(ib, n, GPUREG_BLENDCONTROL0,      blend.dword);
    n = SetReg(ib, n, GPUREG_COLORCONTROL,       0);           // no alpha test
    n = SetReg(ib, n, GPUREG_HICONTROL,          0);           // no hi-Z
    n = SetReg(ib, n, GPUREG_CLIPCONTROL,        clip.dword);
    n = SetReg(ib, n, GPUREG_MODECONTROL,        0);           // no culling, no MSAA
    n = SetReg(ib, n, GPUREG_VTECONTROL,         vte.dword);
    n = SetReg(ib, n, GPUREG_VTXCONTROL,         vtx.dword);
    n = SetReg(ib, n, GPUREG_EDRAMMODECONTROL,   edram.dword);
    n = SetReg(ib, n, GPUREG_OUTPUTPATHCONTROL,  0);           // vertex reuse
    n = SetReg(ib, n, GPUREG_AACONFIG,           0);           // 1x
    n = SetReg(ib, n, GPUREG_AAMASK,             0xFFFF);
    for (DWORD k = 0; k < 6; k++)
        n = SetReg(ib, n, fetchReg + k, tf.dword[k]);

    // 4) Shaders and their literal constants (no runtime constants, see top)
    n = EmitLiterals(ib, n, vs, 0);
    n = EmitLiterals(ib, n, ps, PS_CONSTANT_BASE);
    ib[n++] = PKT3(PM4_LOAD_SHADER, 2);
    ib[n++] = GPULOADTYPE_VERTEX | vs->Phys;
    ib[n++] = vs->Dwords;
    ib[n++] = PKT3(PM4_LOAD_SHADER, 2);
    ib[n++] = GPULOADTYPE_PIXEL | ps->Phys;
    ib[n++] = ps->Dwords;

    // 5) Draw into EDRAM (reads the front buffer)
    n = EmitDraw(ib, n);

    // 6) Resolve EDRAM -> front buffer, once the draw has finished reading it
    ib[n++] = PKT3(PM4_WAIT_FOR_IDLE, 1);
    ib[n++] = 0;

    DWORD dstFmt = s->Format == 50 ? GPUCOLORFORMAT_8_8_8_8 :
                   s->Format == 54 ? GPUCOLORFORMAT_2_10_10_10 : s->Format;
    GPU_COPYCONTROL   cc;  cc.dword = 0;  cc.CopyCommand = GPUCOPYCOMMAND_CONVERT;
    GPU_COPYDESTPITCH cp;  cp.dword = 0;
    cp.CopyDestPitch  = s->Pitch;
    cp.CopyDestHeight = (h + 31) & ~31;

    // The resolve rect: rounded up to 8x8
    if (w8 != w || h8 != h)
    {
        n = SetReg(ib, n, GPUREG_VPORTXSCALE,    FloatBits( w8 * 0.5f));
        n = SetReg(ib, n, GPUREG_VPORTXOFFSET,   FloatBits( w8 * 0.5f));
        n = SetReg(ib, n, GPUREG_VPORTYSCALE,    FloatBits(-(float)h8 * 0.5f));
        n = SetReg(ib, n, GPUREG_VPORTYOFFSET,   FloatBits( h8 * 0.5f));
    }
    GPU_COPYDESTINFO  ci;  ci.dword = 0;
    ci.CopyDestEndian = GPUENDIAN128_8IN32;
    ci.CopyDestFormat = dstFmt;
    ci.CopyDestNumber = GPUSURFACENUMBER_UREPEAT;
    edram.EdramMode = GPUEDRAMMODE_COPY;

    n = SetReg(ib, n, GPUREG_COPYCONTROL,        cc.dword);
    n = SetReg(ib, n, GPUREG_COPYDESTBASE,       fbPhys);
    n = SetReg(ib, n, GPUREG_COPYDESTPITCH,      cp.dword);
    n = SetReg(ib, n, GPUREG_COPYDESTINFO,       ci.dword);
    n = SetReg(ib, n, GPUREG_EDRAMMODECONTROL,   edram.dword);
    n = EmitDraw(ib, n);

    // 7) Done; the restore IB runs next as a second top-level IB
    ib[n++] = PKT3(PM4_WAIT_FOR_IDLE, 1);
    ib[n++] = 0;
    *restoreLen = r;
    return n;
}

static BOOL GpuDraw(DWORD* area, const CAS_SURFACE* s,
                    DWORD level, DWORD refined, DWORD fxaa, DWORD type)
{
    DWORD fbPhys = VirtToPhys(s->Address);
    if (!fbPhys || !s->Tiled)                      // written back: tiled only (as tested)
        return FALSE;
    if (level >= LEVEL_COUNT || (level == 0 && !fxaa))
        return FALSE;
    if (fxaa >= FXAA_COUNT)
        return FALSE;
    const CAS_SHADER* ps = !level ? &g_PsFxaa[fxaa] :
                           type   ? &g_PsXs[refined & 1][fxaa][level - 1] :
                                    &g_PsRcas[refined & 1][fxaa][level - 1];

    DWORD* ib          = g_GpuMem + GPU_SLOTS_OFFSET + (g_GpuSlot % GPU_SLOTS) * GPU_SLOT_DWORDS;
    DWORD* restore     = ib + GPU_RESTORE_OFFSET;
    DWORD  ibPhys      = g_GpuPhys + (DWORD)((BYTE*)ib - (BYTE*)g_GpuMem);
    DWORD  restorePhys = ibPhys + GPU_RESTORE_OFFSET * 4;
    DWORD  frame       = g_GpuFrame + 1;
    int    restoreLen  = 0;

    int n = EmitFrameWait(ib, 0, frame);
    n = EmitPass(ib, n, restore, &restoreLen, restorePhys, s, fbPhys,
                 &g_VsFullscreen, ps);
    if (n < 0 || n > GPU_RESTORE_OFFSET)
        return FALSE;
    FlushRange(ib, ib + GPU_SLOT_DWORDS);

    DWORD phys[2] = { ibPhys, restorePhys };
    int   len[2]  = { n, restoreLen };
    if (!GpuInsertIbs(area, phys, len, 2))
        return FALSE;

    g_GpuFrame = frame;
    g_GpuSlot++;
    return TRUE;
}

// ---------------------------------------------------------------------------
// FPS cap (GTA IV only)
// Waits in the VdSwap hook, right before the frame is handed over, so pictures
// leave at an even pace however long each one took to make. (Waiting after
// D3DDevice_Swap was measured too: 11% of the frames over 36 ms instead of 4%.)
// ---------------------------------------------------------------------------
static KEDELAY_FN         g_KeDelay     = NULL;
static BOOL               g_CapReady    = FALSE;
static ULONGLONG          g_CapFreq     = 0;      // QueryPerformanceCounter ticks per second
static volatile DWORD     g_CapSwaps    = 0;      // swaps since the title change
static volatile BOOL      g_CapReset    = TRUE;   // start over (title change, switched on)
static ULONGLONG          g_CapTarget   = 0;      // 0 = none yet (game's swap thread only)

// Current IRQL from the processor block (r13 + 0x18, as the kernel reads it)
static __declspec(naked) __declspec(noinline) VOID CapCurrentIrql()
{
    __asm
    {
        lbz r3, 0x18(r13)
        blr
    }
}
typedef DWORD (*CAPGET_FN)(VOID);

// The next deadline. Returns how many ticks to wait (0 = late or first frame).
// A frame less than one period late does not move the later deadlines
// (the next frame is shorter and the picture is back on the 2-refresh rhythm).
static ULONGLONG CapPace(ULONGLONG now, ULONGLONG period, ULONGLONG* target)
{
    if (*target == 0)
    {
        *target = now;
        return 0;
    }
    *target += period;
    if (now >= *target && now - *target < period)
        return 0;
    if (now >= *target || *target - now > period)   // late, or a nonsense target
    {
        *target = now;
        return 0;
    }
    return *target - now;
}

// Keeps the hand-over at a fixed point of the TV's refresh. A
// free running clock slides along the refresh; near its edge pictures flip
// between staying 1 and 3 refreshes although no frame is late. The display
// controller tells the line being sent (same registers and masks as the
// kernel's own wait for vblank, 800C6758); the deadline is pulled towards a
// quarter of the refresh by 1/16 of the error. Of 0, 1/4, 1/2 and 3/4 that gave
// the most even picture in GTA IV (96-99% of the pictures up for 2 refreshes).
#define DC_VCOUNTER     (*(volatile DWORD*)0x7FC86530 & 0x3FFF)
#define DC_VHEIGHT      (*(volatile DWORD*)0x7FC86584 & 0xFFF)
// error of 'line' against a quarter of the refresh, in ticks, -refresh/2 .. refresh/2
static LONGLONG CapPhaseError(DWORD line, DWORD height, LONGLONG refresh)
{
    DWORD total = height + height / 24;              // 1080 -> 1125, 720 -> 750
    if (!height || line >= total + total / 8)
        return 0;
    LONGLONG e = (LONGLONG)line * refresh / total - refresh / 4;
    while (e >  refresh / 2) e -= refresh;
    while (e < -refresh / 2) e += refresh;
    return e;
}

// Start of the VdSwap hook, on the game's swap thread
static VOID CapWait()
{
    if (!g_IsGame)
        return;
    if (g_CapSwaps < CAP_FIRST_SWAPS)
    {
        g_CapSwaps++;
        return;
    }
    if (!g_FpsCap || !g_CapReady || g_UiActive || g_GetTitleId() != GTA4_TITLE)
    {
        g_CapTarget = 0;
        return;
    }
    if (((CAPGET_FN)CapCurrentIrql)() != 0)          // PASSIVE_LEVEL only
        return;
    if (g_CapReset)
    {
        g_CapReset  = FALSE;
        g_CapTarget = 0;
    }

    LARGE_INTEGER t;
    QueryPerformanceCounter(&t);
    ULONGLONG now   = (ULONGLONG)t.QuadPart;
    ULONGLONG start = now;
    ULONGLONG wait  = CapPace(now, CAP_PERIOD, &g_CapTarget);
    ULONGLONG most  = g_CapFreq * CAP_MAX_WAIT_US / 1000000;
    if (!wait || wait > most)
        return;

    // Sleep up to CAP_SPIN_US before the deadline (relative, 100 ns units)
    LONGLONG us = (LONGLONG)(wait * 1000000 / g_CapFreq) - CAP_SPIN_US;
    if (us > 0)
    {
        LONGLONG interval = -us * 10;
        g_KeDelay(0, 0, &interval);                  // KernelMode, not alertable
    }
    do
    {
        __emit(0x7FFFFB78);                          // db16cyc (no intrinsic in this XDK)
        QueryPerformanceCounter(&t);
        now = (ULONGLONG)t.QuadPart;
    } while (now - start < wait);
    g_CapTarget -= CapPhaseError(DC_VCOUNTER, DC_VHEIGHT, (LONGLONG)(CAP_PERIOD / 2)) / 16;
}

// Once, at the first game's start
static VOID CapInit()
{
    LARGE_INTEGER f;
    g_KeDelay = (KEDELAY_FN)ResolveFunction("xboxkrnl.exe", ORD_KEDELAYEXECUTION);
    if (!g_KeDelay || !QueryPerformanceFrequency(&f) || f.QuadPart < 1000000)
    {
        Log("fps cap: not available");
        return;
    }
    g_CapFreq = (ULONGLONG)f.QuadPart;
    // The API says 50 MHz, the counter really runs at 49.875 (log: 49861 kHz)
    if (g_CapFreq == 50000000)
        g_CapFreq = 49875000;

    g_CapReady = TRUE;
    Log("fps cap: ready, counter %u Hz", (DWORD)g_CapFreq);
}

// ---------------------------------------------------------------------------
// CORES (GTA IV only). Stack samples in a slow street: on hardware thread 0
// the main thread is busy 88% and two of the game's worker threads wait behind
// it. ON moves those two to hardware thread 5, OFF puts them back.
// Measured in a traffic jam, 20 s turns: 5 is +1.1 fps over 7 rounds (never
// worse), 1 / 2 / 4 are 4 fps slower (another worker of the same set, or the
// audio thread, is there: they run one after the other and the game waits).
// They are the only two of the game's threads on hardware thread 0 with
// priority 14 (their ids change from start to start). Exactly two must be
// there, or nothing is touched. Monitor thread only; no game code is changed.
// ---------------------------------------------------------------------------
#define CORES_FIRST_ID  0xF9000004           // title threads; 0xF9000000 is the main one
#define CORES_IDS       64
#define CORES_SETS      2
#define CORES_PRIORITY  14
#define CORES_TO        5
#define CORES_RETRY_MS  5000                 // the threads appear while the game loads
#define CORES_TRIES     60
// KTHREAD fields (xenia's X_KTHREAD)
#define KT_PROCESSTYPE  0x73                 // 1 = title
#define KT_BASEPRIORITY 0xB9
#define KT_TERMINATED   0xBE
#define KT_CPU          0xBF

static DWORD g_CoresIds[CORES_SETS];         // the two threads, 0 = not looked for yet
static DWORD g_CoresAt = 0;                  // hardware thread they are on now

static BOOL CoresSet(DWORD to, BOOL logThreads)   // logThreads: list them if not found
{
    KESETAFFINITY_FN  setAffinity = (KESETAFFINITY_FN)ResolveFunction("xboxkrnl.exe", ORD_KESETAFFINITYTHREAD);
    OBLOOKUPTHREAD_FN lookup      = (OBLOOKUPTHREAD_FN)ResolveFunction("xboxkrnl.exe", ORD_OBLOOKUPANYTHREAD);
    OBDEREFERENCE_FN  release     = (OBDEREFERENCE_FN)ResolveFunction("xboxkrnl.exe", ORD_OBDEREFERENCEOBJECT);
    if (!setAffinity || !lookup || !release)
        return FALSE;

    if (!g_CoresIds[0])
    {
        DWORD ids[CORES_IDS];
        BYTE  cpu[CORES_IDS], prio[CORES_IDS];
        int   count = 0, found = 0;
        for (int i = 0; i < CORES_IDS; i++)
        {
            BYTE* t = NULL;
            if (!CAS_SUCCESS(lookup(CORES_FIRST_ID + i * 4, &t)) || !t)
                continue;
            if (t[KT_PROCESSTYPE] == 1 && !t[KT_TERMINATED])
            {
                ids[count]  = CORES_FIRST_ID + i * 4;
                cpu[count]  = t[KT_CPU];
                prio[count] = t[KT_BASEPRIORITY];
                count++;
            }
            release(t);
        }
        for (int i = 0; i < count; i++)
            if (cpu[i] == 0 && prio[i] == CORES_PRIORITY)
            {
                if (found < CORES_SETS)
                    g_CoresIds[found] = ids[i];
                found++;
            }
        if (found != CORES_SETS)
        {
            for (int i = 0; logThreads && i < count; i++)
                Log("cores: thread %08X  cpu %u  priority %u", ids[i], cpu[i], prio[i]);
            g_CoresIds[0] = 0;
            return FALSE;
        }
    }

    DWORD from = g_CoresAt;
    Log("cores: threads %08X %08X  %u -> %u", g_CoresIds[0], g_CoresIds[1], from, to);
    BOOL  ok   = TRUE;
    for (int k = 0; k < CORES_SETS; k++)
    {
        BYTE* t = NULL;
        LONG  r = lookup(g_CoresIds[k], &t);
        if (CAS_SUCCESS(r) && t)
        {
            DWORD previous = 0;
            r = t[KT_PROCESSTYPE] == 1 && (t[KT_CPU] == from || t[KT_CPU] == 0) ? setAffinity(t, 1 << to, &previous) : -1;
            release(t);
        }
        if (!CAS_SUCCESS(r))
            Log("cores: thread %08X  %u -> %u  FAILED", g_CoresIds[k], from, to);
        ok = ok && CAS_SUCCESS(r);
    }
    g_CoresAt = to;
    return ok;
}

// ---------------------------------------------------------------------------
// Hook (game's render thread, or whoever calls VdSwap)
// ---------------------------------------------------------------------------
static VOID HookVdSwap(DWORD a1, DWORD a2, DWORD a3, DWORD a4, DWORD a5,
                       DWORD a6, DWORD a7, DWORD a8, DWORD a9, DWORD a10)
{
    // Front buffer size history (hook thread only): only frames of a size
    // that has been steady for a while are touched; a frame of a new size
    // (e.g. the Guide's, before XN_SYS_UI arrives) is left alone.
    static DWORD stableW = 0, stableH = 0, stableCount = 0;

    DWORD level = g_Level, fxaa = g_Fxaa;
    CAS_SURFACE s;
    BOOL read = (level || fxaa) && g_IsGame && g_ShadersOk &&
                a1 >= 0x80000000 && ReadSurface(a2, a6, a7, a9, a10, &s);
    BOOL ok   = read && !g_UiActive;
    if (!ok)
        stableCount = 0;
    else if (s.Width != stableW || s.Height != stableH)
    {
        stableW = s.Width;
        stableH = s.Height;
        stableCount = 0;
    }
    else if (stableCount < STABLE_FRAMES)
        stableCount++;
    ok = ok && stableCount >= STABLE_FRAMES;

    CapWait();
    g_OrigVdSwap(a1, a2, a3, a4, a5, a6, a7, a8, a9, a10);
    if (ok && (level || fxaa))
        GpuDraw((DWORD*)a1, &s, level, g_Refined, fxaa, g_Type);
}

// ---------------------------------------------------------------------------
// Guide entry (hud.xex 17559). The Guide's first tab is HomeTabHostScene; its
// child scene (HomeTabSignedIn on this console, patched by Aurora/xeBuild)
// holds the buttons btnHome, btnSystemLink, btnFileBrowser, btnDiscInTray,
// 28 px tall, one under the other (surveyed with the log on hardware).
// We hook the host's message handler (vtable slot 1; slot 0 is the shared
// dispatcher 0x913E5B08; this+4 = the scene's HXUIOBJ meanwhile) and:
//   - add "XSharper" (an XuiButton with Open Tray's visual) under the LOWEST
//     btn* button, so buttons other plugins add earlier stay above it;
//   - chain NavUp/NavDown through it;
//   - A on it opens the settings IN the same panel: the Guide's buttons are
//     hidden and our rows (same look) take their place; A on a row steps its
//     value and the text changes at once; B goes back to the normal list. The
//     monitor thread saves the change.
// Outside games it is greyed out like System Link: "XSharper (in game only)".
// Icon: Hdd:\XSharper.png through our own button class (see
// HudBtnProc). The PNG is built into the plugin and written there at every
// start, so clearing the cache does no harm.
// shortcut: XUI loads it from a file; upgrade to a memory/section locator
// if the file on the HDD ever bothers.
// shortcut: the button is placed without moving TempScene (Aurora's
// temperatures, at y 173): room for 2 buttons below Open Tray. Upgrade when
// a 3rd plugin wants a row.
// ---------------------------------------------------------------------------
#define HUD_BASE            0x913E0000
#define HUD_DISPATCH_ORIG   0x913E5B08
#define HUD_HOST_VTABLE     ((DWORD*)0x913E1578)     // HomeTabHostScene
#define HUD_HOST_ONMSG      0x913E8D78

// XUI message / notify codes, read from the survey log (XDK names)
#define HUD_XM_NOTIFY       0x0E    // data { dwNotify, hObjSource, ... }
#define HUD_XM_KEYDOWN      0x24    // data { dwKeyCode, ... }
#define HUD_XN_PRESS        7       // XuiNavButton sends only 7 (XuiButton: 7 then 1);
                                    // 2 / 3 = focus in / out

// xam.xex ordinals (xenia xam_table; 0x379-0x37B from hud's own call pattern:
// construct, set string, XuiObjectSetProperty, destruct)
#define ORD_XUICREATEOBJECT          0x325
#define ORD_XUIELEMENTADDCHILD       0x328
#define ORD_XUIELEMENTGETCHILDBYID   0x32A
#define ORD_XUIELEMENTGETFIRSTCHILD  0x32B
#define ORD_XUIELEMENTGETID          0x32E
#define ORD_XUIELEMENTGETNEXT        0x330
#define ORD_XUIELEMENTSETFOCUS       0x337
#define ORD_XUIOBJECTGETPROPERTY     0x347
#define ORD_XUIOBJECTGETPROPERTYID   0x348
#define ORD_XUIPROPVAL_CONSTRUCT     0x379
#define ORD_XUIPROPVAL_DESTRUCT      0x37A
#define ORD_XUIPROPVAL_SETSTRING     0x37B
#define ORD_XUIOBJECTSETPROPERTY     0x37C
#define ORD_XUICONTROLATTACHVISUAL   0x38A

typedef DWORD HUDOBJ;
typedef LONG   (*HUD_ONMSG_FN)(PVOID self, DWORD* msg);
typedef LONG   (*XUIGETHANDLE_FN)(HUDOBJ h, HUDOBJ* out);
typedef LONG   (*XUICREATE_FN)(LPCWSTR cls, HUDOBJ* out);
typedef LONG   (*XUIADDCHILD_FN)(HUDOBJ parent, HUDOBJ child);
typedef LONG   (*XUIBYID_FN)(HUDOBJ h, LPCWSTR id, HUDOBJ* out);
typedef LONG   (*XUIGETID_FN)(HUDOBJ h, LPCWSTR* id);
typedef LONG   (*XUIGETPROPID_FN)(HUDOBJ h, LPCWSTR name, DWORD* id);
typedef LONG   (*XUIPROP_FN)(HUDOBJ h, DWORD id, DWORD index, DWORD* val);
typedef VOID   (*XUIPV_FN)(DWORD* val);
typedef LONG   (*XUIPVSTR_FN)(DWORD* val, LPCWSTR str);
typedef LONG   (*XUIATTACH_FN)(HUDOBJ h);
typedef LONG   (*XUISETFOCUS_FN)(HUDOBJ h);

static struct {
    XUIGETHANDLE_FN FirstChild, Next;
    XUICREATE_FN    Create;
    XUIADDCHILD_FN  AddChild;
    XUIBYID_FN      ById;
    XUIGETID_FN     GetId;
    XUIGETPROPID_FN PropId;
    XUIPROP_FN      GetProp, SetProp;
    XUIPV_FN        PvInit, PvFree;
    XUIPVSTR_FN     PvString;
    XUIATTACH_FN    Attach;
    XUISETFOCUS_FN  SetFocus;
} g_Xui;
static const DWORD g_XuiOrds[] = {
    ORD_XUIELEMENTGETFIRSTCHILD, ORD_XUIELEMENTGETNEXT, ORD_XUICREATEOBJECT,
    ORD_XUIELEMENTADDCHILD, ORD_XUIELEMENTGETCHILDBYID, ORD_XUIELEMENTGETID,
    ORD_XUIOBJECTGETPROPERTYID, ORD_XUIOBJECTGETPROPERTY,
    ORD_XUIOBJECTSETPROPERTY, ORD_XUIPROPVAL_CONSTRUCT, ORD_XUIPROPVAL_DESTRUCT,
    ORD_XUIPROPVAL_SETSTRING, ORD_XUICONTROLATTACHVISUAL, ORD_XUIELEMENTSETFOCUS,
};   // same order as g_Xui
typedef char HudOrdsMatchXui[sizeof(g_XuiOrds) / sizeof(DWORD) == sizeof(g_Xui) / sizeof(PVOID) ? 1 : -1];

#define HUD_BTN_ID     L"btnXSharper"
#define HUD_BTN_CLASS  L"XSharperNavButton"
#define HUD_ICON_PATH  L"file://Hdd:/XSharper.png"    // 32x32 white on transparent

// Our button class (base XuiNavButton, like Open Tray's TrayNavButton): only
// answers the visual's icon request; everything else goes on to the base.
// XM_GET_SOURCE_IMAGE data: { iItem, iData, ..., szPath at +0x10 }; iData 1
// is the row icon (from TrayNavButton's handler, which returns
// sharedres://ico_32x_OpticalMedia.png there).
#define HUD_XM_GET_SOURCE_IMAGE  0x7E1
#define HUD_XM_GET_SOURCE_TEXT   0x7DF   // data { iItem, iData, ?, szText at +0xC }
#define ORD_XUIREGISTERCLASS     0x34A
typedef LONG (*XUIREGCLASS_FN)(const DWORD* cls, HUDOBJ* hClass);
static XUIREGCLASS_FN g_XuiRegisterClass;
static DWORD          g_HudBtnInstance;          // no per-button state needed

static LONG HudBtnCreate(HUDOBJ, PVOID* obj)      { *obj = &g_HudBtnInstance; return 0; }
static LONG HudBtnDestroy(PVOID)                  { return 0; }
static HUDOBJ g_HudBtn = 0;                      // our button in the current scene
#define HUD_ROWS    6
#define HUD_ROWS_ALL 4                             // the first 4: every game; the rest: GTA IV only
static HUDOBJ g_HudRows[HUD_ROWS];                // settings rows
static WCHAR  g_HudValue[HUD_ROWS][8];                   // their values, for a 2nd text slot
static BOOL   g_HudColumn = FALSE;                // value column in place on all rows

static LONG HudBtnProc(HUDOBJ h, DWORD* msg, PVOID)
{
    DWORD* data = msg[0] == 0x14 ? (DWORD*)msg[4] : NULL;
    if (data && msg[1] == HUD_XM_GET_SOURCE_IMAGE && data[1] == 1 && h == g_HudBtn)
    {
        data[4] = (DWORD)HUD_ICON_PATH;
        msg[2]  = TRUE;                           // bHandled
    }
    // The row visual (XuiButtonGuide) has text_Label and text_Label2 and asks
    // for texts iData 0 and 2 (seen on hardware). text_Label2 sits on top of
    // text_Label, so HudValueColumn moves it to the right: the value column.
    if (data && msg[1] == HUD_XM_GET_SOURCE_TEXT && data[1] == 2 && g_HudColumn)
    {
        for (int k = 0; k < HUD_ROWS; k++)
            if (h == g_HudRows[k])
            {
                data[3] = (DWORD)g_HudValue[k];
                msg[2]  = TRUE;
            }
    }
    return 0;
}

// On the Guide's own thread (XUI classes belong to it). Layout as hud.xex
// builds it: +4 name, +8 base, +0x10 ObjectProc, +0x14 Create, +0x18 Destroy.
static BOOL HudRegisterClass()
{
    static int state = 0;                         // 0 not tried, 1 ok, 2 failed
    if (state == 0)
    {
        DWORD cls[10] = { 0 };
        cls[1] = (DWORD)HUD_BTN_CLASS;
        cls[2] = (DWORD)L"XuiNavButton";
        cls[4] = (DWORD)HudBtnProc;
        cls[5] = (DWORD)HudBtnCreate;
        cls[6] = (DWORD)HudBtnDestroy;
        HUDOBJ h = 0;
        LONG r = g_XuiRegisterClass(cls, &h);
        state = CAS_SUCCESS(r) ? 1 : 2;
        if (state == 2)
            Log("hud: register FAILED %08X (plain button, no icon)", r);
    }
    return state == 1;
}

static HUDOBJ        g_HudTried     = 0;      // scene we last inserted into (no retry loop)
static int           g_HudState     = -1;     // look shown: 1 in game, 0 greyed, -1 to set
static volatile BOOL g_HudSaveAsked = FALSE;  // a value changed in the Guide: monitor saves

// The settings rows (hidden until A on XSharper) and what they hid
#define HUD_HIDDEN  16
static const LPCWSTR g_HudRowIds[HUD_ROWS] = { L"btnXsFxaa", L"btnXsCas", L"btnXsRefine", L"btnXsUp",
                                                L"btnXsCap", L"btnXsCores" };
static HUDOBJ g_HudHidden[HUD_HIDDEN];
static int    g_HudHiddenCount = 0;
static BOOL   g_HudSubOpen     = FALSE;
static DWORD         g_HudStrType   = 0;      // XUIElementPropVal type of a string

static VOID WideToAscii(LPCWSTR w, char* out, int size)
{
    int i = 0;
    if (w)
        for (; w[i] && i < size - 1; i++)
            out[i] = w[i] < 0x80 ? (char)w[i] : '?';
    out[i] = 0;
}

// XUIElementPropVal: { type, value... }; 8 dwords leave room for any type.
// Vector (Position): floats at [1..3]; float (Width/Height): [1].
static BOOL HudGetProp(HUDOBJ h, LPCWSTR name, DWORD* val)
{
    DWORD id = 0;
    g_Xui.PvInit(val);
    return CAS_SUCCESS(g_Xui.PropId(h, name, &id)) && CAS_SUCCESS(g_Xui.GetProp(h, id, 0, val));
}

static BOOL HudSetProp(HUDOBJ h, LPCWSTR name, DWORD* val)
{
    DWORD id = 0;
    return CAS_SUCCESS(g_Xui.PropId(h, name, &id)) && CAS_SUCCESS(g_Xui.SetProp(h, id, 0, val));
}

static BOOL HudSetString(HUDOBJ h, LPCWSTR name, LPCWSTR str)
{
    DWORD v[8];
    g_Xui.PvInit(v);
    BOOL ok = CAS_SUCCESS(g_Xui.PvString(v, str)) && HudSetProp(h, name, v);
    g_Xui.PvFree(v);
    return ok;
}

// Copies a property (Visual, Width, Position...) from one element to another;
// addY moves a Position down.
static BOOL HudCopyProp(HUDOBJ from, HUDOBJ to, LPCWSTR name, float addY)
{
    DWORD v[8];
    BOOL ok = HudGetProp(from, name, v);
    if (ok && addY != 0)
        ((float*)v)[2] += addY;
    ok = ok && HudSetProp(to, name, v);
    g_Xui.PvFree(v);
    return ok;
}

static VOID HudGetString(HUDOBJ h, LPCWSTR name, WCHAR* out, int size)
{
    DWORD v[8];
    out[0] = 0;
    if (HudGetProp(h, name, v) && v[0] == g_HudStrType && v[1])
        wcsncpy_s(out, size, (LPCWSTR)v[1], _TRUNCATE);
    g_Xui.PvFree(v);
}

// Show / hide: the element's "Show" BOOL property ({ type, value })
static BOOL HudShow(HUDOBJ h, BOOL show)
{
    DWORD v[8];
    BOOL ok = HudGetProp(h, L"Show", v);
    if (ok)
    {
        v[1] = show;
        ok = HudSetProp(h, L"Show", v);
    }
    g_Xui.PvFree(v);
    return ok;
}

// A button looking like 'model' (visual, size), at height y
static HUDOBJ HudMakeButton(HUDOBJ parent, HUDOBJ model, float modelY, float y,
                            LPCWSTR id, LPCWSTR text)
{
    HUDOBJ btn = 0;
    if (!CAS_SUCCESS(g_Xui.Create(HudRegisterClass() ? HUD_BTN_CLASS : L"XuiButton", &btn)) || !btn)
    {
        Log("hud: XuiCreateObject failed");
        return 0;
    }
    BOOL okId = HudSetString(btn, L"Id", id);
    BOOL vis  = HudCopyProp(model, btn, L"Visual", 0);
    if (vis)
        g_Xui.Attach(btn);
    BOOL size = HudCopyProp(model, btn, L"Width", 0) && HudCopyProp(model, btn, L"Height", 0);
    BOOL pos  = HudCopyProp(model, btn, L"Position", y - modelY);
    BOOL txt  = HudSetString(btn, L"Text", text);
    BOOL add  = CAS_SUCCESS(g_Xui.AddChild(parent, btn));
    if (!(okId && vis && size && pos && txt && add))
    {
        char a[32];
        WideToAscii(id, a, sizeof(a));
        Log("hud: %s  id %d visual %d size %d pos %d text %d add %d",
            a, okId, vis, size, pos, txt, add);
    }
    return add ? btn : 0;
}

// Moves a row's text_Label2 (in its visual) to a value column at the right,
// left of the icon slot
static BOOL HudValueColumn(HUDOBJ row)
{
    HUDOBJ vis = 0, lbl = 0;
    DWORD  w[8], p[8], lw[8];
    BOOL ok = CAS_SUCCESS(g_Xui.FirstChild(row, &vis)) && vis &&
              CAS_SUCCESS(g_Xui.ById(vis, L"text_Label2", &lbl)) && lbl;
    ok = ok && HudGetProp(row, L"Width", w);
    if (ok)
        ok = HudGetProp(lbl, L"Position", p);
    if (ok)
    {
        ((float*)p)[1] = ((float*)w)[1] - 105.0f; // 70 px for "XSharp", then the icon
        ok = HudSetProp(lbl, L"Position", p);
        g_Xui.PvFree(p);
    }
    if (ok && HudGetProp(lbl, L"Width", lw))
    {
        ((float*)lw)[1] = 70.0f;
        HudSetProp(lbl, L"Width", lw);
        g_Xui.PvFree(lw);
    }
    if (ok)
        g_Xui.PvFree(w);
    if (!ok)
        Log("hud: value column not set (text_Label2): values stay in the label");
    return ok;
}

static VOID HudRowTexts()
{
    static const PCWSTR fxaaText[FXAA_COUNT] = { L"OFF", L"FXAA", L"XEdge" };
    wcscpy_s(g_HudValue[0], 8, fxaaText[g_Fxaa % FXAA_COUNT]);
    wcscpy_s(g_HudValue[1], 8, g_LevelText[g_Level % LEVEL_COUNT]);
    wcscpy_s(g_HudValue[2], 8, g_Refined ? L"ON" : L"OFF");
    static const PCWSTR typeText[TYPE_COUNT] = { L"RCAS", L"XSharp" };
    wcscpy_s(g_HudValue[3], 8, typeText[g_Type % TYPE_COUNT]);
    // N/A: not available (reason in the log); ...: not moved yet (happens after the Guide is closed)
    wcscpy_s(g_HudValue[4], 8, !g_FpsCap ? L"OFF" : g_CapReady ? L"30" : L"N/A");
    wcscpy_s(g_HudValue[5], 8, !g_Cores ? L"OFF" : g_CoresFailed ? L"N/A" : g_CoresAt == CORES_TO ? L"ON" : L"...");
    // Re-setting the label (via "" so it really changes) makes the visual
    // ask for the value again. Without the column: "FXAA: ON" in the label.
    static const LPCWSTR labels[HUD_ROWS] = { L"AA", L"Sharpen", L"Refine", L"Type", L"FPS CAP", L"CORES" };
    for (int k = 0; k < HUD_ROWS; k++)
    {
        WCHAR t[40];
        if (g_HudColumn)
            wcscpy_s(t, 40, labels[k]);
        else
            swprintf_s(t, 40, L"%s: %s", labels[k], g_HudValue[k]);
        HudSetString(g_HudRows[k], L"Text", L"");
        HudSetString(g_HudRows[k], L"Text", t);
    }
}

// A on XSharper: hide the panel's other buttons, show our rows
static VOID HudOpenSub(HUDOBJ parent)
{
    g_HudHiddenCount = 0;
    HUDOBJ c = 0;
    for (g_Xui.FirstChild(parent, &c); c; )
    {
        LPCWSTR wid = NULL;
        BOOL row = FALSE;
        for (int k = 0; k < HUD_ROWS; k++)
            row |= c == g_HudRows[k];
        if (!row && g_HudHiddenCount < HUD_HIDDEN &&
            CAS_SUCCESS(g_Xui.GetId(c, &wid)) && wid && wcsncmp(wid, L"btn", 3) == 0 &&
            HudShow(c, FALSE))
            g_HudHidden[g_HudHiddenCount++] = c;
        HUDOBJ n = 0;
        if (!CAS_SUCCESS(g_Xui.Next(c, &n)))
            break;
        c = n;
    }
    HudRowTexts();
    int rows = g_Gta4 ? HUD_ROWS : HUD_ROWS_ALL;
    for (int k = 0; k < rows; k++)
        HudShow(g_HudRows[k], TRUE);
    // Down on the last common row: stops there, or goes on to the GTA IV rows
    HudSetString(g_HudRows[HUD_ROWS_ALL - 1], L"NavDown",
                 g_HudRowIds[g_Gta4 ? HUD_ROWS_ALL : HUD_ROWS_ALL - 1]);
    g_Xui.SetFocus(g_HudRows[0]);
    g_HudSubOpen = TRUE;
}

// B: back to the normal list
static VOID HudCloseSub()
{
    for (int k = 0; k < HUD_ROWS; k++)
        HudShow(g_HudRows[k], FALSE);
    for (int i = 0; i < g_HudHiddenCount; i++)
        HudShow(g_HudHidden[i], TRUE);
    g_HudHiddenCount = 0;
    g_Xui.SetFocus(g_HudBtn);
    g_HudSubOpen = FALSE;
}

// Adds our button (and the hidden settings rows) to 'parent', the scene
// holding btnDiscInTray
static VOID HudInsert(HUDOBJ parent)
{
    // Anchor: the lowest btn* button
    HUDOBJ anchor = 0, c = 0;
    float  anchorY = -1.0f, topY = 100000.0f;
    WCHAR  anchorId[32] = L"";
    for (g_Xui.FirstChild(parent, &c); c; )
    {
        LPCWSTR wid = NULL;
        DWORD pos[8];
        g_Xui.PvInit(pos);                       // freed below whichever way the test goes
        if (CAS_SUCCESS(g_Xui.GetId(c, &wid)) && wid && wcsncmp(wid, L"btn", 3) == 0 &&
            HudGetProp(c, L"Position", pos))
        {
            float y = ((float*)pos)[2];
            if (y < topY)
                topY = y;
            if (y > anchorY)
            {
                anchor  = c;
                anchorY = y;
                wcsncpy_s(anchorId, 32, wid, _TRUNCATE);
            }
        }
        g_Xui.PvFree(pos);
        HUDOBJ n = 0;
        if (!CAS_SUCCESS(g_Xui.Next(c, &n)))
            break;
        c = n;
    }
    if (!anchor)
        return;

    DWORD ht[8];
    float height = HudGetProp(anchor, L"Height", ht) ? ((float*)ht)[1] : 28.0f;
    g_Xui.PvFree(ht);

    HUDOBJ btn = HudMakeButton(parent, anchor, anchorY, anchorY + height, HUD_BTN_ID, L"XSharper");
    if (!btn)
        return;

    // Navigation: anchor -> XSharper -> whatever followed the anchor. The
    // last button points NavDown at itself (stop, no wrap; seen on hardware):
    // then ours does the same and the anchor's NavUp is left alone.
    WCHAR down[32];
    HudGetString(anchor, L"NavDown", down, 32);
    HudSetString(btn, L"NavUp", anchorId);
    if (wcscmp(down, anchorId) == 0)
        HudSetString(btn, L"NavDown", HUD_BTN_ID);
    else if (down[0])
    {
        HudSetString(btn, L"NavDown", down);
        HUDOBJ next = 0;
        if (CAS_SUCCESS(g_Xui.ById(parent, down, &next)) && next)
            HudSetString(next, L"NavUp", HUD_BTN_ID);
    }
    BOOL nav = HudSetString(anchor, L"NavDown", HUD_BTN_ID);

    if (!nav)
        Log("hud: NavDown of the button above not set");
    g_HudBtn   = btn;
    g_HudState = -1;                             // set the in-game look below

    g_HudColumn = TRUE;
    // Settings rows from the top of the panel down, hidden; nav only among
    // themselves (top and bottom point at themselves, like the Guide's own)
    for (int k = 0; k < HUD_ROWS; k++)
    {
        g_HudRows[k] = HudMakeButton(parent, anchor, anchorY, topY + k * height,
                                     g_HudRowIds[k], L"");
        if (g_HudRows[k])
        {
            HudSetString(g_HudRows[k], L"NavUp",   g_HudRowIds[k > 0 ? k - 1 : 0]);
            HudSetString(g_HudRows[k], L"NavDown", g_HudRowIds[k < HUD_ROWS - 1 ? k + 1 : k]);
            g_HudColumn &= HudValueColumn(g_HudRows[k]);
            if (!HudShow(g_HudRows[k], FALSE))
            {
                Log("hud: cannot hide a row (Show property): moved out of sight");
                HudCopyProp(g_HudRows[k], g_HudRows[k], L"Position", 10000.0f);
                g_HudRows[k] = 0;                // settings unavailable this time
            }
        }
    }
    g_HudSubOpen = FALSE;
}

static LONG HudHostOnMessage(PVOID self, DWORD* msg)
{
    HUDOBJ  scene = *(HUDOBJ*)((BYTE*)self + 4);
    DWORD*  data  = msg[0] == 0x14 ? (DWORD*)msg[4] : NULL;   // XUIMessage.pvData

    // A on XSharper / on a row (press notify), B while the rows are shown
    if (g_HudBtn && data)
    {
        BOOL press = msg[1] == HUD_XM_NOTIFY && data[0] == HUD_XN_PRESS;
        if (press && data[1] == g_HudBtn && g_IsGame && g_HudRows[0] && !g_HudSubOpen)
        {
            HUDOBJ parent = 0;
            for (g_Xui.FirstChild(scene, &parent); parent; )
            {
                HUDOBJ ours = 0;
                if (CAS_SUCCESS(g_Xui.ById(parent, HUD_BTN_ID, &ours)) && ours)
                    break;
                HUDOBJ n = 0;
                if (!CAS_SUCCESS(g_Xui.Next(parent, &n)))
                    parent = 0;
                else
                    parent = n;
            }
            if (parent)
                HudOpenSub(parent);
            msg[2] = TRUE;                       // bHandled
            return 0;
        }
        for (int k = 0; press && g_HudSubOpen && k < HUD_ROWS; k++)
            if (data[1] == g_HudRows[k])
            {
                if (k == 0) g_Fxaa = (g_Fxaa + 1) % FXAA_COUNT;
                if (k == 1) g_Level = (g_Level + 1) % LEVEL_COUNT;
                if (k == 2) g_Refined ^= 1;
                if (k == 3) g_Type = (g_Type + 1) % TYPE_COUNT;
                if (k == 5 && g_Gta4)
                {
                    g_CoresFailed = FALSE;
                    g_Cores      ^= 1;
                }
                if (k == 4 && g_Gta4)
                {
                    g_CapReset = TRUE;
                    g_FpsCap   = g_FpsCap ? 0 : CAP_FPS;
                }
                HudRowTexts();
                g_HudSaveAsked = TRUE;
                msg[2] = TRUE;
                return 0;
            }
        if (g_HudSubOpen && msg[1] == HUD_XM_KEYDOWN && data[0] == VK_PAD_B)
        {
            HudCloseSub();
            msg[2] = TRUE;
            return 0;
        }
    }

    LONG hr = ((HUD_ONMSG_FN)HUD_HOST_ONMSG)(self, msg);

    // Outside games greyed out like System Link (Enabled = FALSE) with a hint
    if (g_HudBtn && g_HudState != (g_IsGame ? 1 : 0))
    {
        g_HudState = g_IsGame ? 1 : 0;
        DWORD v[8];
        if (HudGetProp(g_HudBtn, L"Enabled", v))   // a BOOL value: { type, value }
        {
            v[1] = g_HudState;
            HudSetProp(g_HudBtn, L"Enabled", v);
        }
        g_Xui.PvFree(v);
        HudSetString(g_HudBtn, L"Text", g_HudState ? L"XSharper" : L"XSharper (in game only)");
    }

    // The child scene with Open Tray: add our button once per scene
    HUDOBJ sub = 0;
    for (g_Xui.FirstChild(scene, &sub); sub; )
    {
        HUDOBJ tray = 0, ours = 0;
        if (CAS_SUCCESS(g_Xui.ById(sub, L"btnDiscInTray", &tray)) && tray)
        {
            if (CAS_SUCCESS(g_Xui.ById(sub, HUD_BTN_ID, &ours)) && ours)
            {
                if (ours != g_HudBtn)                // same scene, new handle seen
                {
                    g_HudBtn = ours;
                    g_HudSubOpen = FALSE;
                    for (int k = 0; k < HUD_ROWS; k++)
                        if (!CAS_SUCCESS(g_Xui.ById(sub, g_HudRowIds[k], &g_HudRows[k])))
                            g_HudRows[k] = 0;
                }
            }
            else if (sub != g_HudTried)
            {
                g_HudTried = sub;
                HudInsert(sub);
            }
            break;
        }
        HUDOBJ n = 0;
        if (!CAS_SUCCESS(g_Xui.Next(sub, &n)))
            break;
        sub = n;
    }

    return hr;
}

// Monitor thread, every poll: install once hud.xex is loaded at the 17559
// address with the expected handler in place.
static VOID HudHookPoll()
{
    static BOOL done = FALSE;
    if (done)
        return;
    HANDLE hMod = NULL;
    if (!CAS_SUCCESS(XexGetModuleHandle("hud.xex", &hMod)) || !hMod)
        return;
    done = TRUE;
    DWORD base = ((DWORD*)hMod)[6];             // LDR_DATA_TABLE_ENTRY.DllBase
    if (base != HUD_BASE || HUD_HOST_VTABLE[0] != HUD_DISPATCH_ORIG ||
        HUD_HOST_VTABLE[1] != HUD_HOST_ONMSG)
    {
        Log("hud.xex at %08X: not the 17559 layout, no Guide entry", base);
        return;
    }
    PVOID* fn = (PVOID*)&g_Xui;
    for (int i = 0; i < sizeof(g_XuiOrds) / sizeof(g_XuiOrds[0]); i++)
        if (!(fn[i] = ResolveFunction("xam.xex", g_XuiOrds[i])))
        {
            Log("hud: xam ordinal %X missing, no Guide entry", g_XuiOrds[i]);
            return;
        }

    g_XuiRegisterClass = (XUIREGCLASS_FN)ResolveFunction("xam.xex", ORD_XUIREGISTERCLASS);
    if (!g_XuiRegisterClass)
    {
        Log("hud: xam ordinal %X missing, no Guide entry", ORD_XUIREGISTERCLASS);
        return;
    }

    // Not in Hdd:\Cache: that is the system cache; a foreign file there is
    // suspected of the power-offs at game start (cleared cache = games start)
    HANDLE icon = OpenHddFile("Hdd:\\XSharper.png", GENERIC_WRITE, CREATE_ALWAYS);
    if (icon != INVALID_HANDLE_VALUE)
    {
        DWORD written = 0;
        WriteFile(icon, g_IconPng, sizeof(g_IconPng), &written, NULL);
        CloseHandle(icon);
    }
    else
        Log("hud: could not write Hdd:\\XSharper.png (no icon)");

    DWORD v[8];                                  // learn the string type code
    g_Xui.PvInit(v);
    g_Xui.PvString(v, L"x");
    g_HudStrType = v[0];
    g_Xui.PvFree(v);

    HUD_HOST_VTABLE[1] = (DWORD)HudHostOnMessage;   // one aligned word: atomic
    FlushRange(HUD_HOST_VTABLE + 1, HUD_HOST_VTABLE + 2);
    Log("hud: Guide hook installed (string type %u)", g_HudStrType);
}

// ---------------------------------------------------------------------------
// Monitor thread: setup, title changes, combo, stats
// ---------------------------------------------------------------------------
// ---------------------------------------------------------------------------
// Crash guard. Hdd:\XSharper.boot counts boots that did not stay up for
// GUARD_OK_MS; it is deleted once a boot gets that far. After 2 such boots in
// a row the plugin installs no hooks for one boot (log only), so a bug that
// crashes early can never make a boot loop again (one did: the HDD had to
// come out of the console to fix it).
// ---------------------------------------------------------------------------
#define GUARD_PATH      "Hdd:\\XSharper.boot"
#define GUARD_OK_MS     60000
#define GUARD_MAX_FAILS 2
#define GUARD_WAIT      0                     // HDD not reachable yet
#define GUARD_HOOKS     1                     // hooks allowed
#define GUARD_SAFE      2                     // this boot: no hooks

static DWORD CrashGuardStart()
{
    HANDLE h = OpenHddFile(GUARD_PATH, GENERIC_READ | GENERIC_WRITE, OPEN_ALWAYS);
    if (h == INVALID_HANDLE_VALUE)
        return GUARD_WAIT;
    char  c = '0';
    DWORD n = 0;
    ReadFile(h, &c, 1, &n, NULL);
    DWORD fails = (n == 1 && c >= '0' && c <= '9') ? (DWORD)(c - '0') : 0;
    BOOL safe = fails >= GUARD_MAX_FAILS;
    c = safe ? '0' : (char)('1' + fails);       // safe boot resets: next boot tries again
    SetFilePointer(h, 0, NULL, FILE_BEGIN);
    WriteFile(h, &c, 1, &n, NULL);
    SetEndOfFile(h);
    CloseHandle(h);
    if (safe)
        Log("crash guard: the last %u boots ended within %u s: no hooks this boot",
            fails, GUARD_OK_MS / 1000);
    return safe ? GUARD_SAFE : GUARD_HOOKS;
}

static DWORD WINAPI MonitorThread(LPVOID)
{
    DWORD* vdSwap = (DWORD*)ResolveFunction("xboxkrnl.exe", ORD_VDSWAP);
    g_GetTitleId  = (XAMGETCURRENTTITLEID_FN)ResolveFunction("xam.xex", ORD_XAMGETCURRENTTITLEID);

    Log("===== XSharper loaded");

    // Setup waits for the first game: by then the HDD is mounted and the
    // system is fully up. On failure the thread keeps running (log only).
    BOOL setupDone = FALSE;
    BOOL hooked    = FALSE;

    // System notifications: XN_SYS_UI tells when the Guide / system UI opens
    HANDLE listener = XNotifyCreateListener(XNOTIFY_SYSTEM);
    if (!listener)
        Log("notify listener FAILED (no Guide detection)");

    DWORD lastTitle   = 0xFFFFFFFF;
    DWORD guard       = GUARD_WAIT;
    DWORD guardStart  = 0;
    DWORD coresTry = 0, coresTries = 0;

    while (g_Running)
    {
        Sleep(POLL_INTERVAL_MS);
        FlushLog();
        DWORD now = GetTickCount();

        // 0) Guide / system UI open or closed
        if (listener)
        {
            DWORD     id;
            ULONG_PTR param;
            while (XNotifyGetNext(listener, 0, &id, &param))
                if (id == XN_SYS_UI)
                    g_UiActive = param != 0;
        }

        // Crash guard first: nothing is hooked before it allows it
        if (guard == GUARD_WAIT && (guard = CrashGuardStart()) != GUARD_WAIT)
            guardStart = now;
        if (guard == GUARD_HOOKS && guardStart && now - guardStart >= GUARD_OK_MS)
        {
            DeleteFileA(GUARD_PATH);              // this boot stayed up
            guardStart = 0;
        }
        if (guard != GUARD_HOOKS)
            continue;

        HudHookPoll();

        if (!g_GetTitleId)
            continue;

        // 1) Title change -> this game's saved level
        DWORD title = g_GetTitleId();
        if (title != lastTitle)
        {
            lastTitle = title;

            if (!setupDone && IsGameTitle(title))
            {
                setupDone = TRUE;
                GpuInit();
                LoadIni();
                CapInit();
                hooked = vdSwap && g_ShadersOk &&
                         InstallInlineHook("VdSwap", vdSwap, (DWORD)HookVdSwap,
                                           VdSwapTrampoline, (PVOID volatile*)&g_OrigVdSwap);
                Log(hooked ? "hook installed" : "not hooked, disabled");
            }

            g_IsGame = hooked && IsGameTitle(title);
            CAS_TITLE t = { 0 };                  // new games start with everything off
            DWORD     i = FindTitle(title);
            if (g_IsGame && i < g_TitleCount)
                t = g_Titles[i];
            g_Refined     = t.Refined;
            g_Fxaa        = t.Fxaa;
            g_Level       = t.Level;
            g_Type        = t.Type;
            g_FpsCap      = 0;                    // off while the rest is reset
            g_CoresAt     = 0;
            g_CoresFailed = FALSE;
            g_CoresIds[0] = 0;
            g_Gta4        = g_IsGame && title == GTA4_TITLE;
            g_Cores       = g_Gta4 ? t.Cores : 0;
            coresTries    = 0;
            coresTry      = now;                  // first try after CORES_RETRY_MS
            g_CapSwaps    = 0;
            g_CapReset    = TRUE;
            g_FpsCap      = g_Gta4 ? t.Cap : 0;
            Log("title %08X  level %u  refined %u  fxaa %u  type %u  cap %u  cores %u",
                title, g_Level, g_Refined, g_Fxaa, g_Type, g_FpsCap, g_Cores);
        }

        // 2) Settings changed in the Guide
        if (g_HudSaveAsked)
        {
            g_HudSaveAsked = FALSE;
            coresTries     = 0;                   // CORES switched again: search again
            CAS_TITLE t = { title, g_Level, g_Refined, g_Fxaa, g_Type, g_FpsCap, g_Cores };
            if (g_IsGame)
                SetSaved(&t);
            Log("guide: fxaa %u  level %u  refined %u  type %u  cap %u  cores %u",
                g_Fxaa, g_Level, g_Refined, g_Type, g_FpsCap, g_Cores);
        }

        // GTA IV: worker threads moved / put back. They are created while the
        // game loads, so a saved ON is tried again for a while.
        DWORD coresTo = g_Cores ? CORES_TO : 0;
        if (g_Gta4 && !g_UiActive && !g_CoresFailed && coresTo != g_CoresAt &&
            now - coresTry >= CORES_RETRY_MS)
        {
            coresTry = now;
            if (CoresSet(coresTo, coresTries + 1 >= CORES_TRIES))
                coresTries = 0;
            else if (g_CoresIds[0] || ++coresTries >= CORES_TRIES)
            {
                Log("cores: the game's worker threads not found or not movable, option off");
                g_CoresFailed = TRUE;
                if (g_CoresIds[0])
                    CoresSet(0, FALSE);
            }
        }
    }
    return 0;
}

// ---------------------------------------------------------------------------
// Entry
// ---------------------------------------------------------------------------
BOOL APIENTRY DllMain(HANDLE hModule, DWORD reason, LPVOID reserved)
{
    if (reason == DLL_PROCESS_ATTACH)
    {
#if CAS_LOG
        InitializeCriticalSection(&g_LogLock);
#endif
        EXCREATETHREAD_FN pExCreateThread =
            (EXCREATETHREAD_FN)ResolveFunction("xboxkrnl.exe", ORD_EXCREATETHREAD);
        if (!pExCreateThread)
            return TRUE;

        HANDLE hThread = NULL;
        DWORD  threadId;
        if (CAS_SUCCESS(pExCreateThread(&hThread, 0, &threadId, (PVOID)XapiThreadStartup,
                                        (LPTHREAD_START_ROUTINE)MonitorThread, NULL,
                                        0x2 | CREATE_SUSPENDED)) && hThread)
        {
            XSetThreadProcessor(hThread, 4);
            ResumeThread(hThread);
            CloseHandle(hThread);
        }
    }
    else if (reason == DLL_PROCESS_DETACH)
    {
        g_Running = FALSE;
        Sleep(POLL_INTERVAL_MS * 2);
    }
    return TRUE;
}
