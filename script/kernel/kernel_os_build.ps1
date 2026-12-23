# kernel_os_build.ps1
# WOS build entry (Windows PowerShell): user apps -> kernel -> bootable ISO.
#
# Usage:
#   powershell -ExecutionPolicy Bypass -File script/kernel/kernel_os_build.ps1 [-Clean] [-NoGUI]
#
# Dependency:
#   output/kernel/wlang_bootstrap.exe   (run kernel_assemble_build.ps1 first)
#
# Flow:
#   [1/4] compile user apps (init/wnet/shell/wcfg/wlog) -> *.wosa
#   [2/4] embed *.wosa into exec/wosar.w (hex literals, bypasses ext2 12KB cap)
#   [3/4] compile kernel kstart.w -native -> kernel.bin (flat, fixed VMA 0x100000)
#   [4/4] package El Torito + ISO9660 bootable CD -> wosa.iso (pure Python, no GRUB)
#
# Final artifacts (output/kernel/os/):
#   kernel.bin   bare-metal flat kernel (Multiboot v1)
#   wosa.iso     bootable CD image (BIOS, VMware CD-ROM)

param(
    [switch]$Clean,
    [switch]$NoGUI
)

$ErrorActionPreference = "Stop"

$ScriptDir   = Split-Path -Parent $MyInvocation.MyCommand.Path
$ProjectRoot = Split-Path -Parent (Split-Path -Parent $ScriptDir)
$OutDir      = "$ProjectRoot\output\kernel\os"

# --- clean ---
if ($Clean) {
    Write-Host "==> clean: removing output/kernel/os/"
    if (Test-Path $OutDir) { Remove-Item -Recurse -Force $OutDir }
    Write-Host "==> clean done"
    return
}

$WLANG = "$ProjectRoot\output\kernel\wlang_bootstrap.exe"
if (-not (Test-Path $WLANG)) {
    Write-Host "error: compiler not found: $WLANG" -ForegroundColor Red
    Write-Host "       run first: powershell -ExecutionPolicy Bypass -File script/kernel/kernel_assemble_build.ps1" -ForegroundColor Red
    exit 1
}

New-Item -ItemType Directory -Force -Path $OutDir | Out-Null
$utf8     = New-Object System.Text.UTF8Encoding($false)
$UserDir  = "$ProjectRoot\src\kernel\os\user"
$AppNames = @("init", "wnet", "shell", "wcfg", "wlog")

# --- [1/4] compile user-mode apps -> *.wosa ---
# import resolution is CWD-based; cd to src/kernel/os/user so std.* modules resolve
Write-Host "==> [1/4] compile user-mode apps -> *.wosa"
foreach ($n in $AppNames) {
    $src = Join-Path $UserDir "$n.w"
    $out = Join-Path $OutDir "$n.wosa"
    if (-not (Test-Path $src)) {
        Write-Host "error: missing app source: $src" -ForegroundColor Red
        exit 1
    }
    Push-Location $UserDir
    try {
        & $WLANG "$n.w" -app -o $out
        if ($LASTEXITCODE -ne 0) { throw "compile $n.w failed (exit code $LASTEXITCODE)" }
    }
    finally { Pop-Location }
    Write-Host ("   {0}.w -> {1}.wosa ({2} bytes)" -f $n, $n, (Get-Item $out).Length)
}

# --- [2/4] embed WOSA images into exec/wosar.w ---
Write-Host "==> [2/4] embed WOSA images -> exec/wosar.w"
$TplFile   = "$ProjectRoot\src\kernel\os\kernel\exec\wosar.tpl"
$WosarFile = "$ProjectRoot\src\kernel\os\kernel\exec\wosar.w"
if (-not (Test-Path $TplFile)) {
    Write-Host "error: missing template: $TplFile" -ForegroundColor Red
    exit 1
}
$content = [System.IO.File]::ReadAllText($TplFile)
foreach ($n in $AppNames) {
    $bytes = [System.IO.File]::ReadAllBytes((Join-Path $OutDir "$n.wosa"))
    $hex   = [System.BitConverter]::ToString($bytes).Replace("-", "")
    $content = $content.Replace("__HEX_" + $n.ToUpper() + "__", $hex)
}
[System.IO.File]::WriteAllText($WosarFile, $content, $utf8)
Write-Host ("   wrote {0} ({1} bytes)" -f $WosarFile, (Get-Item $WosarFile).Length)

# --- [3/4] compile kernel -> kernel.bin ---
# GUI switch: desktop default GUI_ENABLED=1; -NoGUI sets 0. Toggle, compile, restore.
$GuiCfg     = "$ProjectRoot\src\kernel\os\kernel\exec\gui_cfg.w"
$GuiEnabled = "1"
if ($NoGUI) { $GuiEnabled = "0" }
$GuiCfgOrig = ""
if (Test-Path $GuiCfg) { $GuiCfgOrig = [System.IO.File]::ReadAllText($GuiCfg) }
$GuiCfgNew = $GuiCfgOrig.Replace("w64 GUI_ENABLED = 1;", "w64 GUI_ENABLED = $GuiEnabled;").Replace("w64 GUI_ENABLED = 0;", "w64 GUI_ENABLED = $GuiEnabled;")
[System.IO.File]::WriteAllText($GuiCfg, $GuiCfgNew, $utf8)

Write-Host "==> [3/4] wlang_bootstrap -native -> kernel.bin"
$KernelBin    = "$OutDir\kernel.bin"
$KernelSrcDir = "$ProjectRoot\src\kernel\os\kernel"
Push-Location $KernelSrcDir
try {
    & $WLANG "$KernelSrcDir\kstart.w" -native -o $KernelBin
    $compilerExit = $LASTEXITCODE
}
finally {
    Pop-Location
    # restore gui_cfg.w so the source tree stays clean (git)
    if ($GuiCfgOrig -ne "") { [System.IO.File]::WriteAllText($GuiCfg, $GuiCfgOrig, $utf8) }
}

if ($compilerExit -ne 0) {
    Write-Host "error: kernel compilation failed (exit code $compilerExit)" -ForegroundColor Red
    exit 1
}
if (-not (Test-Path $KernelBin)) {
    Write-Host "error: kernel.bin missing" -ForegroundColor Red
    exit 1
}
Write-Host ("   kernel.bin: {0} bytes" -f (Get-Item $KernelBin).Length)

# --- [4/4] package ISO (El Torito + ISO9660, pure Python, no GRUB) ---
Write-Host "==> [4/4] package El Torito bootable ISO -> wosa.iso"
$IsoPath = "$OutDir\wosa.iso"

# embedded ISO builder (kept ASCII-only so PowerShell 5.x reads this file correctly)
$py = @'
#!/usr/bin/env python3
# El Torito + ISO9660 bootable CD image builder (pure Python, no deps).
# Builds wosa.iso from kernel.bin for BIOS-mode VMware boot.
#
# usage: python _iso_builder.py <kernel.bin> <wosa.iso>
#
# Layout:
#   LBA 0-15  : System Area (zeros)
#   LBA 16    : Primary Volume Descriptor (PVD)
#   LBA 17    : Boot Record Volume Descriptor
#   LBA 18    : Terminator Volume Descriptor
#   LBA 19    : Boot Catalog (El Torito)
#   LBA 20    : loader.bin (2048 bytes, no-emulation boot image)
#   LBA 21..  : kernel.bin (Multiboot image)
#   ...       : Root Directory + Path Tables (Type L / Type M)
#
# loader.bin flow:
#   real mode -> read kernel.bin to 0x100000 (via unreal mode 32-bit addressing)
#             -> switch to 32-bit protected mode -> jump 0x100200 (Multiboot 32->64 stub)
import struct
import sys

SECTOR = 2048
LOADER_SIZE = 2048   # boot image must fill a full CD sector
LOADER_SEG = 0x0000  # El Torito no-emulation: Load Segment must be 0, BIOS loads to 0x0000:0x7C00
KERNEL_LOAD = 0x100000  # Multiboot fixed load address
MAX_CHUNK = 0x20     # max 32 sectors per read (32*2048=64KB, avoids crossing 64KB boundary)


def le16(x): return struct.pack('<H', x & 0xFFFF)
def le32(x): return struct.pack('<I', x & 0xFFFFFFFF)
def be16(x): return struct.pack('>H', x & 0xFFFF)
def be32(x): return struct.pack('>I', x & 0xFFFFFFFF)


def build_loader(kernel_lba, kernel_sectors, sector_shift=11, max_chunk=0x20):
    code = bytearray()
    labels = {}
    relocs = []  # (pos, kind, name)

    def emit(b):
        code.extend(b)

    def lbl(name):
        labels[name] = len(code)

    def rel8(name):
        relocs.append((len(code), 'rel8', name))
        code.append(0)

    def rel16(name):
        relocs.append((len(code), 'rel16', name))
        code.extend([0, 0])

    def off16(name):
        relocs.append((len(code), 'off16', name))
        code.extend([0, 0])

    def farjmp(name, seg):
        code.append(0xEA)                        # jmp far seg:off
        off16(name)
        code.extend([seg & 0xFF, (seg >> 8) & 0xFF])

    def serial(c):
        # send one char to COM1 (0x3F8) and write VGA text screen (0xB8000)
        emit(b'\xB0')                            # mov al, c
        emit(bytes([c]))
        emit(b'\xBA\xF8\x03')                    # mov dx, 0x3F8
        emit(b'\xEE')                            # out dx, al
        emit(b'\x53')                            # push bx
        emit(b'\x06')                            # push es
        emit(b'\xBB\x00\xB8')                    # mov bx, 0xB800
        emit(b'\x8E\xC3')                        # mov es, bx
        emit(b'\x8B\x1E'); off16('cursor')       # mov bx, [cursor]
        emit(b'\x26\x88\x07')                    # mov [es:bx], al
        emit(b'\x26\xC6\x47\x01\x07')            # mov byte [es:bx+1], 0x07
        emit(b'\x83\xC3\x02')                    # add bx, 2
        emit(b'\x89\x1E'); off16('cursor')       # mov [cursor], bx
        emit(b'\x07')                            # pop es
        emit(b'\x5B')                            # pop bx

    def serial32(c):
        # 32-bit protected mode: send one char to COM1 (0x3F8) only
        emit(b'\xB0')                            # mov al, c
        emit(bytes([c]))
        emit(b'\x66\xBA\xF8\x03')                # mov dx, 0x3F8 (66: 16-bit operand)
        emit(b'\xEE')                            # out dx, al

    # ============ 16-bit real mode entry ============
    emit(b'\xFA')                                # cli
    emit(b'\x31\xC0')                            # xor ax, ax
    emit(b'\x8E\xD8')                            # mov ds, ax
    emit(b'\x8E\xC0')                            # mov es, ax
    emit(b'\x8E\xD0')                            # mov ss, ax
    emit(b'\xBC\x00\x7C')                        # mov sp, 0x7C00
    emit(b'\x88\x16'); off16('drive')            # mov [drive], dl
    emit(b'\xE4\x92')                            # in al, 0x92
    emit(b'\x0C\x02')                            # or al, 2
    emit(b'\xE6\x92')                            # out 0x92, al
    serial(ord('L'))                             # log: L=loader entry

    # ============ read loop ============
    lbl('read_loop')
    emit(b'\x66\xA1'); off16('total')            # mov eax, [total]
    emit(b'\x66\x85\xC0')                        # test eax, eax
    emit(b'\x0F\x84'); rel16('boot')             # jz boot
    emit(b'\x66\x3D' + le32(max_chunk))          # cmp eax, max_chunk
    emit(b'\x76'); rel8('cnt_ok')                # jbe cnt_ok
    emit(b'\x66\xB8' + le32(max_chunk))          # mov eax, max_chunk
    lbl('cnt_ok')
    emit(b'\x66\xA3'); off16('cnt')              # mov [cnt], eax
    emit(b'\xA3'); off16('dap_count')            # mov [dap_count], ax
    emit(b'\xC7\x06'); off16('dap_buf_off'); emit(b'\x00\x00')   # mov word [dap_buf_off], 0
    emit(b'\xC7\x06'); off16('dap_buf_seg'); emit(b'\x00\x10')   # mov word [dap_buf_seg], 0x1000
    emit(b'\x66\xA1'); off16('cur_lba')          # mov eax, [cur_lba]
    emit(b'\x66\xA3'); off16('dap_lba')          # mov [dap_lba], eax
    emit(b'\x66\xA1'); off16('cur_lba_hi')       # mov eax, [cur_lba_hi]
    emit(b'\x66\xA3'); off16('dap_lba_hi')       # mov [dap_lba_hi], eax
    emit(b'\x31\xC0')                            # xor ax, ax
    emit(b'\x8E\xD8')                            # mov ds, ax
    emit(b'\x8E\xC0')                            # mov es, ax
    emit(b'\xFB')                                # sti (BIOS INT 13h may need IRQ wait)
    serial(ord('.'))                             # log: .=one read
    emit(b'\xB4\x42')                            # mov ah, 0x42 (extended read)
    emit(b'\x8A\x16'); off16('drive')            # mov dl, [drive]
    emit(b'\xBE'); off16('dap')                  # mov si, dap
    emit(b'\xCD\x13')                            # int 0x13
    emit(b'\x0F\x82'); rel16('error')            # jc error
    emit(b'\xFA')                                # cli

    # ---- rebuild unreal mode (INT 13h clobbers segment limit cache) ----
    emit(b'\xFA')                                # cli
    emit(b'\x31\xC0')                            # xor ax, ax
    emit(b'\x8E\xD8')                            # mov ds, ax
    emit(b'\x0F\x01\x16'); off16('gdtr')         # lgdt [gdtr]
    emit(b'\x0F\x20\xC0')                        # mov eax, cr0
    emit(b'\x0C\x01')                            # or al, 1
    emit(b'\x0F\x22\xC0')                        # mov cr0, eax
    emit(b'\xB8\x10\x00')                        # mov ax, 0x10
    emit(b'\x8E\xD8')                            # mov ds, ax
    emit(b'\x8E\xC0')                            # mov es, ax
    emit(b'\x0F\x20\xC0')                        # mov eax, cr0
    emit(b'\x24\xFE')                            # and al, 0xFE
    emit(b'\x0F\x22\xC0')                        # mov cr0, eax
    farjmp('unreal_cont', 0x0000)                # clear CS pipeline

    # ---- unreal mode copy: 0x10000 -> 0x100000 ----
    lbl('unreal_cont')
    emit(b'\xFC')                                # cld
    emit(b'\x66\xA1'); off16('cnt')              # mov eax, [cnt]
    emit(b'\x66\xC1\xE0' + bytes([sector_shift]))  # shl eax, sector_shift
    emit(b'\x66\x89\xC1')                        # mov ecx, eax
    emit(b'\x66\xBE\x00\x00\x01\x00')            # mov esi, 0x10000
    emit(b'\x66\x8B\x3E'); off16('dest')         # mov edi, [dest]
    emit(b'\x66\x67\xF3\xA4')                    # rep movsb
    emit(b'\x66\x89\x3E'); off16('dest')         # mov [dest], edi
    emit(b'\x66\xA1'); off16('cnt')              # mov eax, [cnt]
    emit(b'\x66\x01\x06'); off16('cur_lba')      # add [cur_lba], eax
    emit(b'\x66\x83\x16'); off16('cur_lba_hi'); emit(b'\x00')  # adc dword [cur_lba_hi], 0
    emit(b'\x66\x29\x06'); off16('total')        # sub [total], eax
    emit(b'\xE9'); rel16('read_loop')            # jmp read_loop

    # ============ switch to 32-bit protected mode ============
    lbl('boot')
    serial(ord('P'))                             # log: P=entering protected mode
    emit(b'\xFA')                                # cli
    emit(b'\x0F\x01\x16'); off16('gdtr')         # lgdt [gdtr]
    emit(b'\x0F\x20\xC0')                        # mov eax, cr0
    emit(b'\x0C\x01')                            # or al, 1
    emit(b'\x0F\x22\xC0')                        # mov cr0, eax
    farjmp('pmode', 0x0008)                      # jmp 0x08:pmode

    lbl('error')
    serial(ord('E'))                             # log: E=read failed
    emit(b'\xF4')                                # hlt
    emit(b'\xEB\xFE')                            # jmp $ (infinite loop)

    # ============ 32-bit protected mode ============
    lbl('pmode')
    emit(b'\xB8\x10\x00\x00\x00')                # mov eax, 0x10
    emit(b'\x8E\xD8')                            # mov ds, ax
    emit(b'\x8E\xC0')                            # mov es, ax
    emit(b'\x8E\xE0')                            # mov fs, ax
    emit(b'\x8E\xE8')                            # mov gs, ax
    emit(b'\x8E\xD0')                            # mov ss, ax
    emit(b'\xBC\x00\x00\x09\x00')                # mov esp, 0x90000
    serial32(ord('K'))                           # log: K=jumping to kernel
    emit(b'\xB8\x02\xB0\xAD\x2B')               # mov eax, 0x2BADB002
    emit(b'\x31\xDB')                            # xor ebx, ebx
    emit(b'\xBA\x00\x02\x10\x00')                # mov edx, 0x100200
    emit(b'\xFF\xE2')                            # jmp edx (keep EAX=magic)

    # ============ data area ============
    pad = (-len(code)) % 8
    emit(b'\x00' * pad)
    lbl('gdt')
    emit(b'\x00' * 8)                            # null
    emit(bytes.fromhex('FFFF0000009ACF00'))      # 32-bit code segment (base 0, 4GB)
    emit(bytes.fromhex('FFFF00000092CF00'))      # 32-bit data segment (base 0, 4GB)
    lbl('gdtr')
    emit(b'\x17\x00')                            # limit = 23
    emit(le32(0x7C00 + labels['gdt']))           # base (linear address)
    lbl('drive')
    emit(b'\x00')
    lbl('cursor')
    emit(b'\x00\x00')                            # VGA text cursor
    lbl('dap')
    emit(b'\x10\x00')                            # size=0x10, reserved=0
    lbl('dap_count')
    emit(b'\x00\x00')
    lbl('dap_buf_off')
    emit(b'\x00\x00')
    lbl('dap_buf_seg')
    emit(b'\x00\x10')                            # = 0x1000
    lbl('dap_lba')
    emit(b'\x00\x00\x00\x00')
    lbl('dap_lba_hi')
    emit(b'\x00\x00\x00\x00')
    lbl('cnt')
    emit(b'\x00\x00\x00\x00')
    lbl('cur_lba')
    emit(le32(kernel_lba))
    lbl('cur_lba_hi')
    emit(b'\x00\x00\x00\x00')
    lbl('total')
    emit(le32(kernel_sectors))
    lbl('dest')
    emit(le32(KERNEL_LOAD))

    # ---- patch relocations ----
    for pos, kind, name in relocs:
        tgt = labels[name]
        if kind == 'rel8':
            rel = tgt - (pos + 1)
            assert -128 <= rel <= 127, 'rel8 out of range: %d' % rel
            code[pos] = rel & 0xFF
        elif kind == 'rel16':
            rel = tgt - (pos + 2)
            assert -32768 <= rel <= 32767, 'rel16 out of range: %d' % rel
            code[pos] = rel & 0xFF
            code[pos + 1] = (rel >> 8) & 0xFF
        elif kind == 'off16':
            tgt = 0x7C00 + labels[name]   # loader lives at 0x7C00, ds=0 uses absolute offset
            assert tgt < 0x10000, 'off16 out of range: 0x%x' % tgt
            code[pos] = tgt & 0xFF
            code[pos + 1] = (tgt >> 8) & 0xFF

    if len(code) > 510:
        raise ValueError('loader code too big: %d > 510' % len(code))
    data = bytearray(code)
    data.extend(b'\x00' * (510 - len(data)))
    data.extend(b'\x55\xAA')                     # 512B virtual sector signature
    data.extend(b'\x00' * (LOADER_SIZE - len(data) - 2))
    data.extend(b'\x55\xAA')                     # whole 2048B boot image signature
    return bytes(data)


def build_dir_record(extent_lba, data_length, is_dir, name):
    len_di = len(name)
    rec = bytearray()
    rec.append(0)                                # record length (patched)
    rec.append(0)                                # extended attribute length
    rec += le32(extent_lba) + be32(extent_lba)   # extent (both endians, LE first)
    rec += le32(data_length) + be32(data_length) # data length
    rec += bytes([126, 12, 7, 0, 0, 0, 0])       # date 2026-12-07
    rec.append(0x02 if is_dir else 0x00)         # file flags
    rec.append(0)                                # file unit size
    rec.append(0)                                # interleave gap
    rec += le16(1) + be16(1)                     # volume seq number
    rec.append(len_di)                           # identifier length
    rec += name
    if len_di % 2 == 0:                          # keep record length even
        rec.append(0)
    rec[0] = len(rec)
    return bytes(rec)


def build_pvd(total_sectors, root_lba, root_size, ptbl_size, ptl_l_lba, ptl_m_lba):
    pvd = bytearray(SECTOR)
    pvd[0] = 1
    pvd[1:6] = b'CD001'
    pvd[6] = 1
    pvd[8:40] = b'WOSA'.ljust(32, b' ')
    pvd[40:72] = b'WOSA_OS'.ljust(32, b' ')
    pvd[80:84] = le32(total_sectors)
    pvd[84:88] = be32(total_sectors)
    pvd[120:122] = le16(1)
    pvd[122:124] = be16(1)
    pvd[124:126] = le16(1)
    pvd[126:128] = be16(1)
    pvd[128:130] = le16(SECTOR)
    pvd[130:132] = be16(SECTOR)
    pvd[132:136] = le32(ptbl_size)
    pvd[136:140] = be32(ptbl_size)
    pvd[140:144] = le32(ptl_l_lba)
    pvd[144:148] = le32(0)
    pvd[148:152] = be32(ptl_m_lba)
    pvd[152:156] = be32(0)
    pvd[156:190] = build_dir_record(root_lba, root_size, True, b'\x00')
    pvd[190:318] = b'WOSA'.ljust(128, b' ')
    pvd[318:446] = b'WOSA'.ljust(128, b' ')
    pvd[446:574] = b'WOSA'.ljust(128, b' ')
    pvd[574:702] = b'WOSA'.ljust(128, b' ')
    pvd[813:830] = b'2026120700000000\x00'
    pvd[830:847] = b'2026120700000000\x00'
    pvd[881] = 1
    return bytes(pvd)


def build_boot_record(catalog_lba):
    br = bytearray(SECTOR)
    br[0] = 0
    br[1:6] = b'CD001'
    br[6] = 1
    br[7:39] = b'EL TORITO SPECIFICATION'.ljust(32, b'\x00')
    br[71:75] = le32(catalog_lba)
    return bytes(br)


def build_terminator():
    t = bytearray(SECTOR)
    t[0] = 0xFF
    t[1:6] = b'CD001'
    t[6] = 1
    return bytes(t)


def build_boot_catalog(loader_lba):
    cat = bytearray(SECTOR)
    # validation entry (0-31)
    cat[0] = 0x01
    cat[1] = 0x00
    cat[4:28] = b'\x00' * 24
    cat[30] = 0x55
    cat[31] = 0xAA
    s = sum(int.from_bytes(cat[i:i + 2], 'little') for i in range(0, 32, 2))
    cat[28:30] = le16((-s) & 0xFFFF)             # checksum
    # initial/default entry (32-63)
    cat[32] = 0x88                               # bootable
    cat[33] = 0x00                               # no-emulation
    cat[34:36] = le16(LOADER_SEG)                # load segment
    cat[36] = 0x00
    cat[37] = 0x00
    cat[38:40] = le16(LOADER_SIZE // 512)        # sector count = 4
    cat[40:44] = le32(loader_lba)                # load RBA
    return bytes(cat)


def build_root_dir(root_lba, kernel_lba, kernel_size, loader_lba, loader_size):
    d = bytearray()
    d += build_dir_record(root_lba, SECTOR, True, b'\x00')
    d += build_dir_record(root_lba, SECTOR, True, b'\x01')
    d += build_dir_record(kernel_lba, kernel_size, False, b'KERNEL.BIN;1')
    d += build_dir_record(loader_lba, loader_size, False, b'LOADER.BIN;1')
    assert len(d) <= SECTOR, 'root dir too big: %d' % len(d)
    return bytes(d) + bytes(SECTOR - len(d))


def build_path_table(root_lba, big_endian):
    pack32 = be32 if big_endian else le32
    pack16 = be16 if big_endian else le16
    pt = bytearray(SECTOR)
    o = 0
    pt[o] = 1                                    # dir identifier length (root = 1)
    pt[o + 1] = 0                                # extended attr length
    pt[o + 2:o + 6] = pack32(root_lba)           # dir LBA
    pt[o + 6:o + 8] = pack16(1)                  # parent dir number
    pt[o + 8] = 0x00                             # identifier (root)
    pt[o + 9] = 0x00                             # padding (odd length)
    return bytes(pt)


def main():
    if len(sys.argv) != 3:
        print('usage: _iso_builder.py <kernel.bin> <wosa.iso>')
        sys.exit(1)
    kernel_path = sys.argv[1]
    out_path = sys.argv[2]

    with open(kernel_path, 'rb') as f:
        kernel = f.read()

    kernel_sectors = (len(kernel) + SECTOR - 1) // SECTOR

    pvd_lba = 16
    boot_rec_lba = 17
    term_lba = 18
    catalog_lba = 19
    loader_lba = 20
    root_lba = 21
    ptl_l_lba = 22
    ptl_m_lba = 23
    kernel_lba = 24
    total_sectors = kernel_lba + kernel_sectors

    loader = build_loader(kernel_lba, kernel_sectors)
    pvd = build_pvd(total_sectors, root_lba, SECTOR, 10, ptl_l_lba, ptl_m_lba)
    boot_rec = build_boot_record(catalog_lba)
    term = build_terminator()
    catalog = build_boot_catalog(loader_lba)
    root_dir = build_root_dir(root_lba, kernel_lba, len(kernel), loader_lba, len(loader))
    ptl_l = build_path_table(root_lba, False)
    ptl_m = build_path_table(root_lba, True)

    iso = bytearray()
    iso.extend(bytes(SECTOR * 16))               # system area (LBA 0-15)
    iso.extend(pvd)
    iso.extend(boot_rec)
    iso.extend(term)
    iso.extend(catalog)
    iso.extend(loader)                           # LBA 20
    iso.extend(root_dir)                         # LBA 21
    iso.extend(ptl_l)                            # LBA 22
    iso.extend(ptl_m)                            # LBA 23
    iso.extend(kernel)                           # LBA 24+
    iso.extend(bytes(kernel_sectors * SECTOR - len(kernel)))

    with open(out_path, 'wb') as f:
        f.write(iso)

    print('OK -> %s' % out_path)
    print('  total sectors : %d' % total_sectors)
    print('  iso size      : %d bytes' % len(iso))
    print('  kernel        : LBA %d, %d sectors, %d bytes' % (kernel_lba, kernel_sectors, len(kernel)))


if __name__ == '__main__':
    main()
'@

$pyFile = Join-Path $OutDir "_iso_builder.py"
[System.IO.File]::WriteAllText($pyFile, $py, $utf8)
$pyExe = "python"
if (-not (Get-Command python -ErrorAction SilentlyContinue)) { $pyExe = "py" }
try {
    & $pyExe $pyFile $KernelBin $IsoPath
    if ($LASTEXITCODE -ne 0) { throw "ISO packaging failed (exit code $LASTEXITCODE)" }
}
finally {
    Remove-Item -Force -ErrorAction SilentlyContinue $pyFile
}

Write-Host ""
Write-Host "==> done:"
Write-Host ("   {0} ({1} bytes)" -f $KernelBin, (Get-Item $KernelBin).Length)
Write-Host ("   {0} ({1} bytes)" -f $IsoPath, (Get-Item $IsoPath).Length)