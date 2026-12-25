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
function New-WorldIcon([string]$kind) {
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
        $edge = [Drawing.SolidBrush]::new((Get-Swatch '142533'))
        $g.FillEllipse($edge,4,4,248,248)
        $clip = [Drawing.Drawing2D.GraphicsPath]::new()
        $clip.AddEllipse(13,13,230,230)
        $g.SetClip($clip)
        $sky = [Drawing.Drawing2D.LinearGradientBrush]::new([Drawing.Point]::new(0,0), [Drawing.Point]::new(0,183),(Get-Swatch '155781'),(Get-Swatch '95E8E2'))
        $g.FillRectangle($sky,0,0,256,256)
        $g.FillEllipse([Drawing.Brushes]::Cornsilk,136,42,67,67)
        Add-Facet $g 'FFE0A2' @(0,165,56,128,82,73,111,70,139,127,200,113,256,144,256,256,0,256)
        Add-Facet $g 'F19B58' @(0,169,61,133,83,75,109,75,141,130,188,136,256,129,256,256,0,256)
        Add-Facet $g '9A3D32' @(0,150,60,119,80,80,90,77,80,115,105,153,176,171,256,138,256,256,0,256)
        Add-Facet $g '522B39' @(0,164,87,189,184,143,256,149,256,256,0,256)
        Add-Facet $g 'FFCD7F' @(0,192,88,194,149,165,213,154,143,177,85,217,0,218)
        $g.ResetClip()
        if($kind -eq 'server') {
            foreach($top in @(126,187)){
                $g.FillRectangle($edge,78,$top,170,60)
                $g.FillRectangle([Drawing.Brushes]::AliceBlue,87,($top+8),152,44)
                $g.FillRectangle($edge,100,($top+24),68,12)
                $g.FillEllipse([Drawing.Brushes]::SeaGreen,194,($top+15),30,30)
            }
        }
        $g.Dispose()
        $clip.Dispose()
        $sky.Dispose()
        $edge.Dispose()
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
New-WorldIcon 'client'
New-WorldIcon 'server'
