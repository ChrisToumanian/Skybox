# Build the two Windows icon resources from resolution-independent artwork.
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Drawing
function Get-Swatch([string]$rgb) {
    [Drawing.ColorTranslator]::FromHtml("#$rgb")
}
function Add-Facet($canvas, $color, [int[]]$xy) {
    $points = for ($i=0; $i -lt $xy.Count; $i+=2) { [Drawing.Point]::new($xy[$i],$xy[$i+1]) }
    $brush = [Drawing.SolidBrush]::new((Get-Swatch $color))
    $canvas.FillPolygon($brush,[Drawing.Point[]]$points)
    $brush.Dispose()
}
function Add-SkyboxCube($g) {
    # The upright O in skybox.png. Round the silhouette but keep the rim and
    # center seam crisp, including at the smallest taskbar sizes.
    $outline = [Drawing.Drawing2D.GraphicsPath]::new()
    $outline.AddBezier(119,13,125,9,131,9,137,13)
    $outline.AddBezier(220,62,226,66,229,71,229,78)
    $outline.AddBezier(229,178,229,185,226,190,220,194)
    $outline.AddBezier(137,243,131,247,125,247,119,243)
    $outline.AddBezier(36,194,30,190,27,185,27,178)
    $outline.AddBezier(27,78,27,71,30,66,36,62)
    $outline.CloseFigure()
    Add-Facet $g '012F4A' @(128,10,229,70,229,186,128,246,27,186,27,70)
    Add-Facet $g '004963' @(128,128,229,70,229,186,128,246)
    Add-Facet $g '00C7B9' @(128,10,229,70,128,130,27,70)
    Add-Facet $g '012D48' @(128,38,184,71,128,104,72,71)
    $border = [Drawing.Pen]::new([Drawing.Color]::White,16)
    $g.DrawPath($border,$outline)
    $border.Dispose()
    $outline.Dispose()
}
function New-SkyboxIcon([string]$kind) {
    $sizes = @(16,20,24,32,40,48,64,96,128,256)
    $stream = [IO.File]::Create("$PSScriptRoot/../src/$kind/$kind.ico")
    $writer = [IO.BinaryWriter]::new($stream)
    $writer.Write([uint16]0)
    $writer.Write([uint16]1)
    $writer.Write([uint16]$sizes.Count)
    $offset = 6+16*$sizes.Count
    $frames = @()
    foreach ($size in $sizes) {
        $canvas = [Drawing.Bitmap]::new(512,512)
        $g = [Drawing.Graphics]::FromImage($canvas)
        $g.SmoothingMode = 'AntiAlias'
        $g.ScaleTransform(2,2)
        Add-SkyboxCube $g
        if($kind -eq 'server') {
            $g.TranslateTransform(0,6)
            $edge = [Drawing.SolidBrush]::new((Get-Swatch '082E42'))
            $panel = [Drawing.SolidBrush]::new((Get-Swatch '124860'))
            $led = [Drawing.SolidBrush]::new((Get-Swatch '35FFE1'))
            $g.FillRectangle([Drawing.Brushes]::White,65,108,190,140)
            $g.FillRectangle($edge,75,118,170,120)
            foreach($top in @(118,181)){
                $g.FillRectangle($panel,80,$top,160,54)
                $g.FillRectangle([Drawing.Brushes]::White,95,($top+20),67,13)
                $g.FillEllipse($led,191,($top+11),32,32)
            }
            $g.FillRectangle([Drawing.Brushes]::White,75,173,170,10)
            $edge.Dispose()
            $panel.Dispose()
            $led.Dispose()
        }
        $g.Dispose()
        $bmp = [Drawing.Bitmap]::new($size,$size)
        $g = [Drawing.Graphics]::FromImage($bmp)
        $g.InterpolationMode = 'HighQualityBicubic'
        $g.PixelOffsetMode = 'HighQuality'
        $g.DrawImage($canvas,0,0,$size,$size)
        $g.Dispose()
        $canvas.Dispose()
        $png = [IO.MemoryStream]::new()
        $bmp.Save($png,[Drawing.Imaging.ImageFormat]::Png)
        $bmp.Dispose()
        $frames += ,$png.ToArray()
        $writer.Write([byte]($size%256))
        $writer.Write([byte]($size%256))
        $writer.Write([uint16]0)
        $writer.Write([uint16]1)
        $writer.Write([uint16]32)
        $writer.Write([uint32]$png.Length)
        $writer.Write([uint32]$offset)
        $offset += $png.Length
        $png.Dispose()
    }
    foreach ($data in $frames) { $writer.Write([byte[]]$data) }
    $writer.Dispose()
}
New-SkyboxIcon 'client'
New-SkyboxIcon 'server'
