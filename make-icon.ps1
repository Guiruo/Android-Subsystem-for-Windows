# Extract the original Explorer Patcher properties icon from shell32.dll
# (resource ID 40, icon index 39 -- ep_setup SetIconLocation(..., 40 - 1),
# ep_gui LoadIconW(hShell32, MAKEINTRESOURCEW(40))) and embed it as
# app.ico / app-icon.png. Small ico entries are BMP/DIB, only 256 is PNG.
# On failure the bundled app.ico is kept and the build continues.
$ErrorActionPreference = 'Stop'
try {
    Add-Type -AssemblyName System.Drawing
    Add-Type -TypeDefinition @'
using System;
using System.Runtime.InteropServices;
public static class IconExtract {
    [DllImport("user32.dll", CharSet = CharSet.Unicode)]
    public static extern uint PrivateExtractIconsW(string file, int index,
        int cx, int cy, IntPtr[] icons, uint[] ids, uint count, uint flags);
    [DllImport("user32.dll")]
    public static extern bool DestroyIcon(IntPtr icon);
}
'@

    $shell32 = Join-Path $env:SystemRoot 'System32\shell32.dll'
    $iconIndex = 39

    function Get-IconBitmap([int]$size) {
        $icons = New-Object IntPtr[] 1
        $ids = New-Object uint32[] 1
        $count = [IconExtract]::PrivateExtractIconsW(
            $shell32, $iconIndex, $size, $size, $icons, $ids, 1, 0)
        if ($count -lt 1 -or $icons[0] -eq [IntPtr]::Zero) {
            throw "PrivateExtractIcons failed for size $size"
        }
        try {
            $icon = [System.Drawing.Icon]::FromHandle($icons[0])
            $bmp = $icon.ToBitmap()
            if ($bmp.Width -ne $size -or $bmp.Height -ne $size) {
                $resized = New-Object System.Drawing.Bitmap($size, $size,
                    [System.Drawing.Imaging.PixelFormat]::Format32bppArgb)
                $g = [System.Drawing.Graphics]::FromImage($resized)
                $g.InterpolationMode =
                    [System.Drawing.Drawing2D.InterpolationMode]::HighQualityBicubic
                $g.DrawImage($bmp, 0, 0, $size, $size)
                $g.Dispose(); $bmp.Dispose()
                $bmp = $resized
            }
            return $bmp
        } finally {
            [void][IconExtract]::DestroyIcon($icons[0])
        }
    }

    function ConvertTo-Dib([System.Drawing.Bitmap]$bmp) {
        $w = $bmp.Width; $h = $bmp.Height
        $rect = New-Object System.Drawing.Rectangle(0, 0, $w, $h)
        $data = $bmp.LockBits($rect,
            [System.Drawing.Imaging.ImageLockMode]::ReadOnly,
            [System.Drawing.Imaging.PixelFormat]::Format32bppArgb)
        $stride = $data.Stride
        $pixels = New-Object byte[] ($stride * $h)
        [System.Runtime.InteropServices.Marshal]::Copy($data.Scan0, $pixels, 0, $pixels.Length)
        $bmp.UnlockBits($data)

        $maskRow = [int]([math]::Ceiling($w / 32.0) * 4)
        $imageSize = $w * $h * 4 + $maskRow * $h
        $ms = New-Object System.IO.MemoryStream
        $bw = New-Object System.IO.BinaryWriter($ms)
        $bw.Write([uint32]40)            # BITMAPINFOHEADER size
        $bw.Write([int32]$w)
        $bw.Write([int32]($h * 2))       # XOR + AND mask height
        $bw.Write([uint16]1)             # planes
        $bw.Write([uint16]32)            # bits per pixel
        $bw.Write([uint32]0)             # compression: BI_RGB
        $bw.Write([uint32]$imageSize)
        $bw.Write([int32]0); $bw.Write([int32]0)
        $bw.Write([uint32]0); $bw.Write([uint32]0)
        # XOR mask: bottom-up BGRA rows
        for ($y = $h - 1; $y -ge 0; $y--) {
            $bw.Write($pixels, $y * $stride, $w * 4)
        }
        # AND mask: all zero (alpha channel carries transparency)
        $bw.Write([byte[]](New-Object byte[] ($maskRow * $h)))
        $bw.Flush()
        $bytes = $ms.ToArray()
        $bw.Dispose(); $ms.Dispose()
        return ,$bytes
    }

    $sizes = @(16, 24, 32, 48, 64, 128, 256)
    $entries = @{}
    foreach ($s in $sizes) {
        $bmp = Get-IconBitmap $s
        if ($s -ge 256) {
            $ms = New-Object System.IO.MemoryStream
            $bmp.Save($ms, [System.Drawing.Imaging.ImageFormat]::Png)
            $entries[$s] = [byte[]]$ms.ToArray()
            [System.IO.File]::WriteAllBytes(
                (Join-Path $PSScriptRoot 'SurfaceTabletMode\app-icon.png'), $entries[$s])
            $ms.Dispose()
        } else {
            $entries[$s] = [byte[]](ConvertTo-Dib $bmp)
        }
        $bmp.Dispose()
    }

    $icoPath = Join-Path $PSScriptRoot 'SurfaceTabletMode\app.ico.new'
    $fs = [System.IO.File]::Create($icoPath)
    $bw = New-Object System.IO.BinaryWriter($fs)
    $bw.Write([uint16]0)            # reserved
    $bw.Write([uint16]1)            # type: icon
    $bw.Write([uint16]$sizes.Count)
    $offset = 6 + 16 * $sizes.Count
    foreach ($s in $sizes) {
        $dim = if ($s -ge 256) { 0 } else { $s }
        $bw.Write([byte]$dim)
        $bw.Write([byte]$dim)
        $bw.Write([byte]0)
        $bw.Write([byte]0)
        $bw.Write([uint16]1)
        $bw.Write([uint16]32)
        $bw.Write([uint32]$entries[$s].Length)
        $bw.Write([uint32]$offset)
        $offset += $entries[$s].Length
    }
    foreach ($s in $sizes) { $bw.Write([byte[]]$entries[$s]) }
    $bw.Flush()
    $written = $fs.Length
    $bw.Dispose(); $fs.Dispose()
    if ($written -ne $offset) { throw "ico size mismatch: $written vs $offset" }
    Move-Item -Force $icoPath (Join-Path $PSScriptRoot 'SurfaceTabletMode\app.ico')
    Write-Host "ico bytes: $written" 
    Write-Host "Original shell32.dll icon (index $iconIndex) embedded."
} catch {
    Write-Host "Icon generation skipped: $($_.Exception.Message)"
    exit 1
}
