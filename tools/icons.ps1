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
        # The tilted, open turquoise cube is the O in the Skybox wordmark.
        Add-Facet $g 'FFFFFF' @(4,51,158,4,253,95,217,213,89,252,1,155)
        Add-Facet $g '082E42' @(24,63,152,24,232,101,202,198,94,231,18,148)
        Add-Facet $g '094660' @(24,63,112,147,94,231,18,148)
        Add-Facet $g '08C5C0' @(24,63,152,24,232,101,112,147)
        Add-Facet $g '042E40' @(67,71,144,47,193,94,120,121)
        Add-Facet $g '00667A' @(67,71,144,47,139,62,81,81)
        if($kind -eq 'server') {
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
