# Makes the app icon (JoyConHub.ico).
#
#   Draw the built-in icon:   powershell -ExecutionPolicy Bypass -File make_icon.ps1
#   Use your own artwork:     powershell -ExecutionPolicy Bypass -File make_icon.ps1 -Picture my_icon.png
#
# Your own picture should be square, at least 256 x 256, with a transparent background.
param([string]$Picture = '')

Add-Type -AssemblyName System.Drawing

function Get-Color([string]$Hex) { [System.Drawing.ColorTranslator]::FromHtml($Hex) }
function Get-Brush([string]$Hex) { New-Object System.Drawing.SolidBrush (Get-Color $Hex) }

function Add-Dot($G, $Hex, $X, $Y, $R) { $G.FillEllipse((Get-Brush $Hex), [float]($X - $R), [float]($Y - $R), [float](2 * $R), [float](2 * $R)) }

# Rounded box around a center point
function Add-Box($G, $Hex, $X, $Y, $W, $H, $R) {
	$D = 2 * $R; $L = $X - $W / 2; $T = $Y - $H / 2
	$Path = New-Object System.Drawing.Drawing2D.GraphicsPath
	$Path.AddArc([float]$L, [float]$T, [float]$D, [float]$D, 180, 90)
	$Path.AddArc([float]($L + $W - $D), [float]$T, [float]$D, [float]$D, 270, 90)
	$Path.AddArc([float]($L + $W - $D), [float]($T + $H - $D), [float]$D, [float]$D, 0, 90)
	$Path.AddArc([float]$L, [float]($T + $H - $D), [float]$D, [float]$D, 90, 90)
	$Path.CloseFigure()
	$G.FillPath((Get-Brush $Hex), $Path)
}

function Add-Buttons($G, $Hex, $X, $Y) {
	foreach ($Offset in @(0, -77), @(0, 77), @(-77, 0), @(77, 0)) { Add-Dot $G $Hex ($X + $Offset[0]) ($Y + $Offset[1]) 39 }
}

# Both Joy-Cons are drawn 1000 units tall.
function Add-JoyCon1Left($G, [bool]$Detailed) {
	$Ink = '#2A0A06'
	$Path = New-Object System.Drawing.Drawing2D.GraphicsPath
	$Path.AddArc(0, 0, 420, 420, 180, 90)
	$Path.AddLine(210, 0, 430, 0)
	$Path.AddLine(430, 0, 430, 1000)
	$Path.AddLine(430, 1000, 210, 1000)
	$Path.AddArc(0, 580, 420, 420, 90, 90)
	$Path.CloseFigure()
	$G.FillPath((Get-Brush '#FF3C28'), $Path)
	if ($Detailed) {
		Add-Box $G $Ink 280 140 136 40 6
		Add-Dot $G $Ink 212 341 78
		Add-Buttons $G $Ink 212 607
	} else {
		Add-Dot $G $Ink 212 341 110
	}
}

function Add-JoyCon2Right($G, [bool]$Detailed) {
	$Ink = '#F4F4F4'; $Accent = '#9BDCFF'
	Add-Box $G $Accent 40 505 80 870 8
	$Path = New-Object System.Drawing.Drawing2D.GraphicsPath
	$Path.AddLine(67, 0, 177, 0)
	$Path.AddBezier(177, 0, 355, 0, 437, 130, 437, 400)
	$Path.AddLine(437, 400, 437, 600)
	$Path.AddBezier(437, 600, 437, 870, 355, 1000, 177, 1000)
	$Path.AddLine(177, 1000, 67, 1000)
	$Path.CloseFigure()
	$G.FillPath((Get-Brush '#1E8CF0'), $Path)
	if ($Detailed) {
		Add-Box $G $Ink 170 130 114 40 4
		Add-Box $G $Ink 170 130 40 114 4
		Add-Buttons $G $Ink 245 334
		$G.DrawEllipse((New-Object System.Drawing.Pen (Get-Color $Accent), 26), 161, 522, 168, 168)
	} else {
		$G.DrawEllipse((New-Object System.Drawing.Pen (Get-Color $Ink), 60), 155, 516, 180, 180)
	}
}

function New-Graphics($Bitmap) {
	$G = [System.Drawing.Graphics]::FromImage($Bitmap)
	$G.SmoothingMode = 'AntiAlias'
	$G.PixelOffsetMode = 'HighQuality'
	$G.InterpolationMode = 'HighQualityBicubic'
	return $G
}

# Draws at 1024 x 1024. Small icons drop the tile and the tiny buttons so they stay readable.
function New-Master([int]$Size) {
	$Master = New-Object System.Drawing.Bitmap 1024, 1024
	$G = New-Graphics $Master
	$bSmall = $Size -le 32
	$Height = 740
	if ($bSmall) { $Height = 1000 } else { Add-Box $G '#2D2D2D' 512 512 1000 1000 225 }
	$Width = $Height * 0.437
	$Gap = $Height * 0.05
	$Top = 512 - $Height / 2

	$State = $G.Save()
	$G.TranslateTransform(512 - $Gap / 2 - $Width, $Top); $G.ScaleTransform($Height / 1000, $Height / 1000)
	Add-JoyCon1Left $G ($Size -ge 32)
	$G.Restore($State)
	$G.TranslateTransform(512 + $Gap / 2, $Top); $G.ScaleTransform($Height / 1000, $Height / 1000)
	Add-JoyCon2Right $G ($Size -ge 32)
	$G.Dispose()
	return $Master
}

$Sizes = 16, 24, 32, 48, 64, 128, 256
$Images = foreach ($Size in $Sizes) {
	$Master = if ($Picture) { [System.Drawing.Image]::FromFile((Resolve-Path $Picture)) } else { New-Master $Size }
	$Bitmap = New-Object System.Drawing.Bitmap $Size, $Size
	$G = New-Graphics $Bitmap
	$G.DrawImage($Master, 0, 0, $Size, $Size)
	$G.Dispose()
	$Master.Dispose()

	$Stream = New-Object System.IO.MemoryStream
	$Bitmap.Save($Stream, [System.Drawing.Imaging.ImageFormat]::Png)
	if ($Size -eq 256) { $Bitmap.Save("$PSScriptRoot\JoyConHub.png", [System.Drawing.Imaging.ImageFormat]::Png) }
	$Bitmap.Dispose()
	, $Stream.ToArray()
}

# .ico = header, one 16-byte entry per size, then the PNG files
$Out = New-Object System.IO.BinaryWriter ([System.IO.File]::Create("$PSScriptRoot\JoyConHub.ico"))
$Out.Write([uint16]0); $Out.Write([uint16]1); $Out.Write([uint16]$Sizes.Count)
$Offset = 6 + 16 * $Sizes.Count
for ($I = 0; $I -lt $Sizes.Count; $I++) {
	$Byte = [byte]($Sizes[$I] % 256) # 0 means 256
	$Out.Write($Byte); $Out.Write($Byte); $Out.Write([byte]0); $Out.Write([byte]0)
	$Out.Write([uint16]1); $Out.Write([uint16]32)
	$Out.Write([uint32]$Images[$I].Length); $Out.Write([uint32]$Offset)
	$Offset += $Images[$I].Length
}
foreach ($Image in $Images) { $Out.Write([byte[]]$Image) }
$Out.Close()
