# build.ps1 -- compile the Solar System Simulator with MSYS2 UCRT64 g++.
#
# There is no `make` on this machine, so this script is the build system.
# It compiles each .cpp only when the source is newer than its .obj, then
# links statically so the resulting .exe runs anywhere without needing
# libfreeglut.dll / libstdc++-6.dll / libgcc_s_seh-1.dll on the PATH.
#
#   .\build.ps1              incremental build
#   .\build.ps1 -Clean       wipe build\ first
#   .\build.ps1 -Run         build then launch
#   .\build.ps1 -Debug       -O0 -g instead of -O2
#
# =============================================================================
# HOW A C++ PROGRAM IS ACTUALLY BUILT
# =============================================================================
# "Compiling" is two separate jobs, and almost every build error you will ever
# hit belongs to exactly one of them. Telling them apart is most of the skill.
#
#   src\Scene.cpp  --[ COMPILE ]-->  build\Scene.o  --+
#   src\Hud.cpp    --[ COMPILE ]-->  build\Hud.o    --+--[ LINK ]--> SolarSystem.exe
#   src\main.cpp   --[ COMPILE ]-->  build\main.o   --+       ^
#        ...                                                  |
#                                          libfreeglut.a, opengl32, glu32, ...
#
# COMPILE (one .cpp at a time, `g++ -c`). The preprocessor pastes in every
#   #include, then the compiler checks the syntax and types of that one file and
#   emits machine code into a .o. Each .cpp is compiled in total isolation and
#   knows nothing of the others -- which is exactly what headers are for: they
#   are the promises ("this function exists, here is its signature") that let
#   Scene.cpp call into Ephemeris.cpp without seeing its source.
#   Failures here read like `error: 'Vec3' was not declared`, and they name a
#   file and a line number.
#
# LINK (all .o files at once, plus libraries). The linker matches every promise
#   to a real definition and stitches them into one executable.
#   Failures here read like `undefined reference to 'glutCreateWindow'` -- no
#   line number, because the code was fine; a *definition* was missing. That
#   almost always means a library was not listed, or was listed in the wrong
#   place. See the -l flags near the bottom.
#
# The payoff of the split: edit one .cpp and only that file recompiles. That is
# what the timestamp check further down implements, and it is why a one-line
# change takes ~5 seconds instead of the ~51 a full rebuild costs.
#
# -----------------------------------------------------------------------------
# WHERE THE COMPILER COMES FROM
# -----------------------------------------------------------------------------
# Windows ships no C++ compiler. This project uses MSYS2, a package manager that
# provides real GNU tools built for Windows. MSYS2 offers several toolchains in
# parallel; the two that matter:
#
#   MINGW64  links against msvcrt.dll -- a compatibility C runtime frozen in the
#            1990s, with a famously incomplete printf.
#   UCRT64   links against the Universal CRT, Microsoft's modern C runtime that
#            has shipped as a Windows component since Windows 10.
#
# This project uses UCRT64, which is why `objdump -p build\SolarSystem.exe`
# lists api-ms-win-crt-*.dll: those are the UCRT's forwarder DLLs, part of
# Windows itself. Notably absent from that list are freeglut.dll, libstdc++-6.dll
# and libgcc_s_seh-1.dll -- the -static flags below are what removed them.
# =============================================================================

# PowerShell's answer to command-line flags. Declaring them as [switch] means
# `.\build.ps1 -Clean -Run` just works, with $Clean/$Run set to $true.
param(
    [switch]$Clean,
    [switch]$Run,
    [switch]$Debug
)

# Abort on the first error rather than blundering on and linking a stale object.
$ErrorActionPreference = 'Stop'

# Paths are derived from *this script's* location, never from the caller's
# working directory, so the build behaves identically however it is invoked.
$root = Split-Path -Parent $MyInvocation.MyCommand.Definition
$src  = Join-Path $root 'src'
$out  = Join-Path $root 'build'
$exe  = Join-Path $out  'SolarSystem.exe'

# --- Locate the toolchain --------------------------------------------------
$gpp = (Get-Command g++ -ErrorAction SilentlyContinue).Source
if (-not $gpp) {
    Write-Host "g++ not found on PATH." -ForegroundColor Red
    Write-Host "Install MSYS2 and open a UCRT64 shell, or add C:\msys64\ucrt64\bin to PATH."
    exit 1
}

# freeglut's headers and libs. The MSYS2 prefix is derived from where g++ lives
# so this keeps working if the toolchain moves.
#
# g++ sits at  C:\msys64\ucrt64\bin\g++.exe, so two Split-Paths climb to
# C:\msys64\ucrt64, whose include\ and lib\ hold every UCRT64 package.
# Hard-coding the prefix would break the moment MSYS2 were installed elsewhere.
$prefix  = Split-Path -Parent (Split-Path -Parent $gpp)
$incDir  = Join-Path $prefix 'include'
$libDir  = Join-Path $prefix 'lib'

# Fail early and legibly. Without this check the build would run for a minute
# and then die with a wall of `fatal error: GL/freeglut.h: No such file`.
if (-not (Test-Path (Join-Path $incDir 'GL\freeglut.h'))) {
    Write-Host "freeglut headers not found under $incDir" -ForegroundColor Red
    Write-Host "Install with:  pacman -S mingw-w64-ucrt-x86_64-freeglut"
    exit 1
}

if ($Clean -and (Test-Path $out)) { Remove-Item -Recurse -Force $out }
New-Item -ItemType Directory -Force -Path $out | Out-Null

# --- Flags -----------------------------------------------------------------
# -O2 lets the optimiser reorder and inline aggressively, which is what keeps
# ~8000 Kepler solves per frame affordable. -O0 -g does the opposite and keeps
# the machine code in step with the source, so a debugger can single-step it and
# variables are not "optimised out". Never ship -O0; never debug -O2.
$opt = if ($Debug) { @('-O0','-g') } else { @('-O2') }

# FREEGLUT_STATIC makes the header declare the entry points without dllimport,
# which is required when linking against libfreeglut.a rather than the DLL.
#
# In detail: a function imported from a DLL is reached through a pointer in an
# import table, and __declspec(dllimport) is what tells the compiler to emit
# that indirection. freeglut.h applies it by default. Linking the *static*
# archive means the code is pasted straight into the exe with no import table
# at all, so the indirection has to be switched off -- otherwise the link fails
# on `undefined reference to __imp__glutInit`. That leading __imp_ is the tell.
#
# -Wall -Wextra turn on the warnings that catch real bugs. This project compiles
# with zero warnings under both; keep it that way, because the first warning you
# tolerate is the one that hides the next twenty.
$cxxflags = @(
    '-std=c++17','-Wall','-Wextra','-pipe',
    '-DFREEGLUT_STATIC'
) + $opt + @("-I$incDir")

# Order matters for static linking: freeglut first, then GL, then the Win32
# libraries it calls into.
#
# The GNU linker reads left to right, keeping a running list of symbols still
# unresolved. When it reaches a library it pulls in only the members that
# satisfy something *already* outstanding, then moves on and never looks back.
# So a library must appear AFTER whatever needs it. freeglut calls into
# opengl32 and gdi32, therefore freeglut is listed first. Reverse them and you
# get undefined references to functions that are demonstrably present -- the
# single most confusing error in C++ linking, and now you know its cause.
#
#   -static             bundle the static libs rather than importing DLLs
#   -static-libgcc      \  fold GCC's own runtimes into the exe, so the result
#   -static-libstdc++   /  does not need libgcc_s_seh-1.dll / libstdc++-6.dll
#   -mwindows           mark the PE subsystem as GUI, so double-clicking the exe
#                       does not open a console behind it. main.cpp's
#                       attachParentConsole() is the counterpart that wins back
#                       printf when the program *is* launched from a terminal.
$ldflags = @(
    "-L$libDir",
    '-static','-static-libgcc','-static-libstdc++',
    '-mwindows'
)

# -lfoo tells the linker to look for libfoo.a (or libfoo.dll.a).
#   freeglut  windowing and input
#   opengl32  the OpenGL 1.1 entry points Windows exposes
#   glu32     the GL Utility library: gluSphere, gluPerspective, gluLookAt,
#             gluProject -- this project leans on all four
#   winmm     multimedia timers, used by freeglut for glutGet(GLUT_ELAPSED_TIME)
#   gdi32     pixel formats and device contexts, i.e. how a GL context is
#             attached to a window on Windows in the first place
#   user32 / kernel32 / ole32 / shell32 / advapi32
#             core Win32: windows and messages, processes, COM, shell, registry
$libs = @(
    '-lfreeglut_static','-lopengl32','-lglu32',
    '-lwinmm','-lgdi32','-luser32','-lkernel32','-lole32','-lshell32','-ladvapi32'
)

# Some freeglut packages ship the static archive as libfreeglut.a instead of
# libfreeglut_static.a; pick whichever is actually present.
#
# The current MSYS2 package is one of them -- ucrt64\lib holds libfreeglut.a and
# libfreeglut.dll.a, with no libfreeglut_static.a -- so on this machine the
# fallback below is the branch that actually runs.
if (-not (Test-Path (Join-Path $libDir 'libfreeglut_static.a'))) {
    $libs[0] = '-lfreeglut'
}

# --- Did the flags change since last time? ---------------------------------
# The timestamp check further down compares each source against its object, but
# an object file carries NO record of the flags it was compiled with. Without
# the stamp below, running
#
#     .\build.ps1            (release, -O2)
#     .\build.ps1 -Debug     (expecting -O0 -g)
#
# would find every object newer than its source, print "Everything up to date",
# and leave you debugging the optimised binary -- with the cursor jumping
# between unrelated lines and locals reading "<optimized out>". That is an easy
# hour lost inside gdb, chasing a problem that is not in the code.
#
# The general rule: a build is stale if its INPUTS changed, and the flags are an
# input just as much as the source text is. Recording them and comparing is the
# whole fix.
$stampFile    = Join-Path $out '.buildflags'
$stamp        = ($cxxflags + $ldflags + $libs) -join ' '
$flagsChanged = $true
if (Test-Path $stampFile) {
    $flagsChanged = ((Get-Content $stampFile -Raw).Trim() -ne $stamp)
}
if ($flagsChanged -and (Get-ChildItem -Path $out -Filter '*.o' -ErrorAction SilentlyContinue)) {
    Write-Host "  Build flags changed - rebuilding everything." -ForegroundColor DarkYellow
}

# --- Compile ---------------------------------------------------------------
# Sorted only so the build log reads the same way every time; the compiler does
# not care, and these files could equally be built in parallel.
$sources = Get-ChildItem -Path $src -Filter '*.cpp' | Sort-Object Name
$objects = @()
$compiled = 0
$failed = $false

foreach ($f in $sources) {
    $obj = Join-Path $out ($f.BaseName + '.o')
    $objects += $obj

    # Rebuild if the object is missing or older than ANY header (cheap and
    # correct; a real dependency scan is overkill for a dozen files).
    #
    # This is the whole idea behind `make`, in five lines: a target is stale if
    # it is older than anything it was built from. The conservative part is
    # "ANY header" -- touching Format.h rebuilds all ten files even though only
    # two include it. Erring this way costs a few seconds; erring the other way
    # links an object compiled against a struct layout that no longer exists,
    # and you get a crash with no bad line of code to find.
    #
    # (g++ -MMD can emit exact per-file header dependencies if you ever want the
    # precise version. Note also that this Measure-Object runs once per source
    # file though its result never changes -- hoisting it above the loop is a
    # tidy first exercise in this script.)
    $newestHeader = (Get-ChildItem -Path $src -Filter '*.h' |
                    Measure-Object -Property LastWriteTime -Maximum).Maximum
    $needs = $true
    if ((Test-Path $obj) -and (-not $flagsChanged)) {
        $objTime = (Get-Item $obj).LastWriteTime
        if ($objTime -gt $f.LastWriteTime -and $objTime -gt $newestHeader) { $needs = $false }
    }
    if (-not $needs) { continue }

    Write-Host ("  CXX  " + $f.Name) -ForegroundColor DarkCyan
    # @cxxflags is PowerShell splatting: expand the array into separate
    # arguments rather than passing one space-joined string.
    & $gpp @cxxflags '-c' $f.FullName '-o' $obj
    if ($LASTEXITCODE -ne 0) { $failed = $true; break }
    $compiled++
}

if ($failed) {
    Write-Host "`nCompilation failed." -ForegroundColor Red
    exit 1
}

# --- Link ------------------------------------------------------------------
# Relink if anything was recompiled, or if the exe is missing entirely (which
# covers -Clean and a half-finished earlier run).
if ($compiled -gt 0 -or -not (Test-Path $exe)) {
    Write-Host "  LINK SolarSystem.exe" -ForegroundColor DarkCyan
    & $gpp @objects '-o' $exe @ldflags @libs
    if ($LASTEXITCODE -ne 0) {
        Write-Host "`nLink failed." -ForegroundColor Red
        exit 1
    }
} else {
    Write-Host "  Everything up to date." -ForegroundColor DarkGray
}

# Record the flags this build used, so the next run can detect a change.
# Written only after a successful link -- if the build failed, the objects on
# disk do NOT correspond to these flags, and stamping them would make the next
# run skip work it still needs to do.
Set-Content -Path $stampFile -Value $stamp -Encoding utf8

$size = [math]::Round((Get-Item $exe).Length / 1MB, 2)
Write-Host "`nBuilt $exe  ($size MB)" -ForegroundColor Green

if ($Run) {
    Write-Host "Launching..." -ForegroundColor Green
    & $exe
}
