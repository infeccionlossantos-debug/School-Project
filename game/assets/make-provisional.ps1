$ErrorActionPreference = "Stop"
Add-Type -AssemblyName System.Drawing

$root = Split-Path -Parent $MyInvocation.MyCommand.Path
foreach ($dir in @("sprites\default", "sprites\types", "sprites\species", "backgrounds", "effects", "music", "sounds")) {
    New-Item -ItemType Directory -Force -Path (Join-Path $root $dir) | Out-Null
}

$art = @"
using System;
using System.Drawing;
using System.Drawing.Imaging;
using System.IO;
using System.Runtime.InteropServices;

public static class ProvisionalArt {
    static uint Bits(int value) { return unchecked((uint)value); }

    static void Cell(byte[] pix, int stride, int ox, int oy, int cell, int gx, int gy, int dx, int dy, int argb) {
        int px = ox + (gx + dx) * cell;
        int py = oy + (gy + dy) * cell;
        uint color = Bits(argb);
        byte a = (byte)(color >> 24);
        byte r = (byte)(color >> 16);
        byte g = (byte)(color >> 8);
        byte b = (byte)color;
        for (int y = 0; y < cell; y++) {
            int row = py + y;
            if (row < 0 || row >= 128) continue;
            for (int x = 0; x < cell; x++) {
                int col = px + x;
                if (col < ox || col >= ox + 128) continue;
                int i = row * stride + col * 4;
                pix[i] = b; pix[i + 1] = g; pix[i + 2] = r; pix[i + 3] = a;
            }
        }
    }

    static void Blit(byte[] pix, int stride, int frame, string[] rows, int body, int dark, int comb, int beak, int extra, int dx, int dy, int variant) {
        int ox = frame * 128;
        for (int gy = 0; gy < rows.Length; gy++) {
            string row = rows[gy];
            for (int gx = 0; gx < row.Length; gx++) {
                char c = row[gx];
                int color = 0;
                if (c == 'B') color = body;
                else if (c == 'D') color = dark;
                else if (c == 'C') color = comb;
                else if (c == 'K') color = beak;
                else if (c == 'E') color = unchecked((int)0xFF201810);
                else if (c == 'F') color = unchecked((int)0xFFC4A060);
                else if (c == 'W') color = dark;
                else if (c == 'T') color = extra;
                else if (c == 'S') color = extra;
                if (color == 0) continue;
                int shift = dx;
                if (variant == 3 && (c == 'W' || c == 'K')) shift += 1;
                if (variant == 5 && (c == 'K' || c == 'C')) shift += 1;
                Cell(pix, stride, ox, 0, 8, gx, gy, shift, dy, color);
            }
        }
        if (variant == 7) Cell(pix, stride, ox, 0, 8, 12, 2, 0, 0, unchecked((int)0xFFFFE060));
        if (variant == 8) Cell(pix, stride, ox, 0, 8, 3, 4, 0, 0, unchecked((int)0xAA66FF88));
        if (variant == 10) Cell(pix, stride, ox, 0, 8, 2, 6, 0, 0, unchecked((int)0xAAFFE080));
        if (variant == 12) Cell(pix, stride, ox, 0, 8, 4, 13, 0, 0, body);
    }

    public static void Sheet(string path, bool front, int body, int dark, int comb, int beak, int extra) {
        string[] back = new string[] {
            "................",
            "......CCC.......",
            ".....CCCCC......",
            "....TTTTBB......",
            "...TTBBBBBB.....",
            "..TTTBBBBBBB....",
            "..TTBBBBBBBB....",
            "...BBBBBBBBB....",
            "....BBBBBBBB....",
            "...WWBBBBWW.....",
            "..BBBBBBBBBB....",
            "...BBBBBBBB.....",
            "....FFFFFF......",
            "....FF..FF......",
            "....FF..FF......",
            "................"
        };
        string[] face = new string[] {
            "................",
            "......CCC.......",
            ".....CCCCC......",
            "....BBBBBBB.....",
            "...BBBBBBBBB....",
            "..BBEBBBEBBB....",
            "..BBBBBBBBBB....",
            "...BBKBBBB......",
            "....BBBBBB......",
            "...WWBBBBWW.....",
            "..WWWBBBBWWW....",
            "...BBBBBBBB.....",
            "....FFFFFF......",
            "....FF..FF......",
            "....FF..FF......",
            "................"
        };
        string[] rows = front ? face : back;
        int frames = 14;
        using (Bitmap bmp = new Bitmap(128 * frames, 128, PixelFormat.Format32bppArgb)) {
            var data = bmp.LockBits(new Rectangle(0, 0, bmp.Width, bmp.Height), ImageLockMode.WriteOnly, PixelFormat.Format32bppArgb);
            byte[] pix = new byte[Math.Abs(data.Stride) * bmp.Height];
            int[] dx = new int[] { 0, 0, 1, 2, 0, 2, -1, 2, 0, 1, 0, 0, 0, 0 };
            int[] dy = new int[] { 0, -1, 0, 0, 0, 0, 1, -1, -1, 0, -1, 1, 2, -2 };
            int[] variant = new int[] { 0, 0, 2, 3, 0, 5, 6, 7, 8, 9, 10, 11, 12, 13 };
            for (int frame = 0; frame < frames; frame++) {
                Blit(pix, data.Stride, frame, rows, body, dark, comb, beak, extra, dx[frame], dy[frame], variant[frame]);
            }
            Marshal.Copy(pix, 0, data.Scan0, pix.Length);
            bmp.UnlockBits(data);
            Directory.CreateDirectory(Path.GetDirectoryName(path));
            bmp.Save(path, ImageFormat.Png);
        }
    }

    public static void Background(string path) {
        using (Bitmap bmp = new Bitmap(640, 360, PixelFormat.Format32bppArgb)) {
            var data = bmp.LockBits(new Rectangle(0, 0, 640, 360), ImageLockMode.WriteOnly, PixelFormat.Format32bppArgb);
            byte[] pix = new byte[Math.Abs(data.Stride) * 360];
            for (int y = 0; y < 360; y++) {
                for (int x = 0; x < 640; x++) {
                    int i = y * data.Stride + x * 4;
                    byte r = 120, g = 190, b = 230;
                    if (y > 150) { r = 90; g = 160; b = 90; }
                    if (y > 210) { r = 62; g = 140; b = 64; }
                    if (y > 250) { r = 48; g = 120; b = 52; }
                    int hill = 170 + (int)(18 * Math.Sin(x * 0.04));
                    if (y > hill && y < 230) { r = 78; g = 150; b = 86; }
                    pix[i] = b; pix[i + 1] = g; pix[i + 2] = r; pix[i + 3] = 255;
                }
            }
            Marshal.Copy(pix, 0, data.Scan0, pix.Length);
            bmp.UnlockBits(data);
            bmp.Save(path, ImageFormat.Png);
        }
    }

    public static void Spark(string path, int argb) {
        using (Bitmap bmp = new Bitmap(64, 64, PixelFormat.Format32bppArgb)) {
            var data = bmp.LockBits(new Rectangle(0, 0, 64, 64), ImageLockMode.WriteOnly, PixelFormat.Format32bppArgb);
            byte[] pix = new byte[Math.Abs(data.Stride) * 64];
            uint color = Bits(argb);
            byte a = (byte)(color >> 24), r = (byte)(color >> 16), g = (byte)(color >> 8), b = (byte)color;
            for (int y = 8; y < 56; y++) {
                for (int x = 28; x < 36; x++) { int i = y * data.Stride + x * 4; pix[i] = b; pix[i+1] = g; pix[i+2] = r; pix[i+3] = a; }
            }
            for (int x = 8; x < 56; x++) {
                for (int y = 28; y < 36; y++) { int i = y * data.Stride + x * 4; pix[i] = b; pix[i+1] = g; pix[i+2] = r; pix[i+3] = a; }
            }
            Marshal.Copy(pix, 0, data.Scan0, pix.Length);
            bmp.UnlockBits(data);
            bmp.Save(path, ImageFormat.Png);
        }
    }

    public static void Wav(string path, int rate, double seconds, double freq, double freq2, bool noise) {
        int count = (int)(rate * seconds);
        using (var stream = new FileStream(path, FileMode.Create, FileAccess.Write))
        using (var w = new BinaryWriter(stream)) {
            int dataBytes = count * 2;
            w.Write(System.Text.Encoding.ASCII.GetBytes("RIFF"));
            w.Write(36 + dataBytes);
            w.Write(System.Text.Encoding.ASCII.GetBytes("WAVE"));
            w.Write(System.Text.Encoding.ASCII.GetBytes("fmt "));
            w.Write(16);
            w.Write((short)1);
            w.Write((short)1);
            w.Write(rate);
            w.Write(rate * 2);
            w.Write((short)2);
            w.Write((short)16);
            w.Write(System.Text.Encoding.ASCII.GetBytes("data"));
            w.Write(dataBytes);
            var rnd = new Random(freq.GetHashCode());
            for (int i = 0; i < count; i++) {
                double t = (double)i / rate;
                double env = Math.Min(1.0, t / 0.02) * Math.Min(1.0, (seconds - t) / 0.05);
                double wave = noise ? (rnd.NextDouble() * 2 - 1) : Math.Sign(Math.Sin(2 * Math.PI * freq * t));
                if (freq2 > 0) wave = 0.5 * wave + 0.5 * Math.Sign(Math.Sin(2 * Math.PI * freq2 * t));
                short sample = (short)(wave * env * 9000);
                w.Write(sample);
            }
        }
    }
}
"@
Add-Type -TypeDefinition $art -ReferencedAssemblies System.Drawing

function Palette($name) {
    switch ($name) {
        "normal" { return @(0xFFCC5544, 0xFF8A3030, 0xFFDD3030, 0xFFFFB040, 0xFF884422) }
        "agua"   { return @(0xFF3A7FDB, 0xFF1C4C90, 0xFF69C8FF, 0xFFFFD060, 0xFF204060) }
        "roca"   { return @(0xFF8A7560, 0xFF5C4838, 0xFFB0A090, 0xFFD8C090, 0xFF3A3028) }
        "sombra" { return @(0xFF5A3A78, 0xFF2E1848, 0xFFB070D0, 0xFFE0C0A0, 0xFF180818) }
        "fuego"  { return @(0xFFE06020, 0xFFA02810, 0xFFFF5030, 0xFFFFD060, 0xFF401008) }
        default  { return @(0xFFF0D080, 0xFFC8A040, 0xFFFFF0C0, 0xFFFFE080, 0xFF806020) }
    }
}

$types = @("normal", "agua", "roca", "sombra", "fuego", "luz")
foreach ($tipo in $types) {
    $p = Palette $tipo
    [ProvisionalArt]::Sheet((Join-Path $root "sprites\types\${tipo}_espalda.png"), $false, $p[0], $p[1], $p[2], $p[3], $p[4])
    [ProvisionalArt]::Sheet((Join-Path $root "sprites\types\${tipo}_frente.png"), $true, $p[0], $p[1], $p[2], $p[3], $p[4])
}
$p = Palette "normal"
[ProvisionalArt]::Sheet((Join-Path $root "sprites\default\espalda.png"), $false, $p[0], $p[1], $p[2], $p[3], $p[4])
[ProvisionalArt]::Sheet((Join-Path $root "sprites\default\frente.png"), $true, $p[0], $p[1], $p[2], $p[3], $p[4])

$species = @(
    @("gallo_granja", "roca"), @("gallo_mojado", "agua"), @("gallo_mareado", "sombra"), @("gallo_viejo", "roca"),
    @("gallo_salvaje", "roca"), @("gallo_rabioso", "fuego"), @("gallo_loco", "sombra"), @("gallo_fuerte", "roca"),
    @("gallo_agil", "luz"), @("gallo_fungico", "sombra"), @("gallo_siniestro", "sombra"), @("gallo_despiadado", "sombra"),
    @("gallo_guardian", "fuego"), @("gallo_radioactivo", "luz"), @("gallo_shiny", "luz"), @("gallo_legendario", "luz")
)
$accent = 0
foreach ($entry in $species) {
    $p = Palette $entry[1]
    $mark = [int](0xFF000000 -bor (($accent * 40) -shl 16) -bor (255 -shl 8) -bor (80 + $accent * 10))
    [ProvisionalArt]::Sheet((Join-Path $root ("sprites\species\" + $entry[0] + "_espalda.png")), $false, $p[0], $p[1], $p[2], $p[3], $mark)
    [ProvisionalArt]::Sheet((Join-Path $root ("sprites\species\" + $entry[0] + "_frente.png")), $true, $p[0], $p[1], $p[2], $p[3], $mark)
    $accent++
}

[ProvisionalArt]::Background((Join-Path $root "backgrounds\campo.png"))
[ProvisionalArt]::Spark((Join-Path $root "effects\golpe.png"), [int]0xFFFFF0A0)
[ProvisionalArt]::Spark((Join-Path $root "effects\cura.png"), [int]0xFF66FF88)
[ProvisionalArt]::Wav((Join-Path $root "music\menu.wav"), 22050, 1.6, 262, 392, $false)
[ProvisionalArt]::Wav((Join-Path $root "music\batalla.wav"), 22050, 1.2, 196, 294, $false)
[ProvisionalArt]::Wav((Join-Path $root "sounds\seleccion.wav"), 22050, 0.08, 880, 0, $false)
[ProvisionalArt]::Wav((Join-Path $root "sounds\ataque.wav"), 22050, 0.12, 180, 0, $true)
[ProvisionalArt]::Wav((Join-Path $root "sounds\dano.wav"), 22050, 0.14, 120, 0, $true)
[ProvisionalArt]::Wav((Join-Path $root "sounds\critico.wav"), 22050, 0.2, 520, 780, $false)
[ProvisionalArt]::Wav((Join-Path $root "sounds\cura.wav"), 22050, 0.22, 660, 880, $false)
[ProvisionalArt]::Wav((Join-Path $root "sounds\victoria.wav"), 22050, 0.45, 523, 659, $false)
[ProvisionalArt]::Wav((Join-Path $root "sounds\derrota.wav"), 22050, 0.4, 196, 146, $false)
Write-Output "assets listos"
