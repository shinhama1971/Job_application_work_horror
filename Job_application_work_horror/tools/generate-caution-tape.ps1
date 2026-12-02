# ============================================================================
# 研究所の前の「立入禁止」のテープの画像を生成する。
# 出力: assets/texture/caution_tape.png（1024x128、横にくり返して貼れる）
# 実行: powershell -ExecutionPolicy Bypass -File tools/generate-caution-tape.ps1
#
# 黄色の地に、黒い文字「KEEP OUT  立入禁止」を2回並べ、上下の縁に黒い線を引く。
# 雨ざらしの汚れ（ノイズでくすませる・下の縁から上へ伸びる泥の染み）と、文字のかすれを加える。
# 画像の左右の端がつながるよう、ノイズは横の周期を画像の幅に合わせている。乱数の種を固定しているので毎回同じ画像になる。
# ============================================================================

$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Drawing

$source = @'
using System;
using System.Drawing;
using System.Drawing.Drawing2D;
using System.Drawing.Imaging;
using System.Drawing.Text;

public static class CautionTapeGenerator
{
    const int Width = 1024;
    const int Height = 128;

    static float Hash(int x, int y, int seed)
    {
        unchecked
        {
            int h = x * 374761393 + y * 668265263 + seed * 144665;
            h = (h ^ (h >> 13)) * 1274126177;
            h ^= h >> 16;
            return (h & 0xFFFFFF) / (float)0xFFFFFF;
        }
    }

    // 横の周期が period のマス目で、左右の端がつながる値のノイズ
    static float TiledNoise(float x, float y, int period, int seed)
    {
        int ix = (int)Math.Floor(x);
        int iy = (int)Math.Floor(y);
        float fx = x - ix;
        float fy = y - iy;
        fx = fx * fx * (3 - 2 * fx);
        fy = fy * fy * (3 - 2 * fy);
        int x0 = ((ix % period) + period) % period;
        int x1 = (x0 + 1) % period;
        float a = Hash(x0, iy, seed), b = Hash(x1, iy, seed);
        float c = Hash(x0, iy + 1, seed), d = Hash(x1, iy + 1, seed);
        return (a + (b - a) * fx) * (1 - fy) + (c + (d - c) * fx) * fy;
    }

    static float Fbm(float u, float v, int seed)
    {
        float sum = 0, amplitude = 0.5f;
        int period = 8;
        for (int octave = 0; octave < 4; ++octave)
        {
            sum += TiledNoise(u * period, v * period / 8.0f, period, seed + octave * 31) * amplitude;
            amplitude *= 0.5f;
            period *= 2;
        }
        return sum;
    }

    public static void Generate(string path)
    {
        using (var bitmap = new Bitmap(Width, Height, PixelFormat.Format32bppArgb))
        {
            using (var g = Graphics.FromImage(bitmap))
            {
                g.SmoothingMode = SmoothingMode.AntiAlias;
                g.TextRenderingHint = TextRenderingHint.AntiAliasGridFit;
                g.Clear(Color.FromArgb(255, 242, 196, 18));
                // 上下の縁の黒い線
                using (var edge = new SolidBrush(Color.FromArgb(255, 18, 16, 14)))
                {
                    g.FillRectangle(edge, 0, 6, Width, 9);
                    g.FillRectangle(edge, 0, Height - 15, Width, 9);
                }
                // 文字（太いゴシック体。無ければ Arial Black）を、半分の幅ごとに2回描く
                string[] families = { "Yu Gothic UI", "Meiryo", "Arial Black" };
                FontFamily family = null;
                foreach (string name in families)
                {
                    try { family = new FontFamily(name); break; } catch (ArgumentException) { }
                }
                if (family == null) { family = FontFamily.GenericSansSerif; }
                using (var font = new Font(family, 44, FontStyle.Bold, GraphicsUnit.Pixel))
                using (var ink = new SolidBrush(Color.FromArgb(255, 16, 14, 12)))
                {
                    var format = new StringFormat { Alignment = StringAlignment.Center, LineAlignment = StringAlignment.Center, FormatFlags = StringFormatFlags.NoWrap };
                    for (int i = 0; i < 2; ++i)
                    {
                        var rect = new RectangleF(i * Width / 2f, 0, Width / 2f, Height);
                        g.DrawString("KEEP OUT  立入禁止", font, ink, rect, format);
                    }
                }
            }

            // 汚れとかすれ：1画素ずつ、ノイズで色をくすませ、文字と線の黒を所々削る
            var data = bitmap.LockBits(new Rectangle(0, 0, Width, Height), ImageLockMode.ReadWrite, PixelFormat.Format32bppArgb);
            int stride = data.Stride;
            byte[] pixels = new byte[stride * Height];
            System.Runtime.InteropServices.Marshal.Copy(data.Scan0, pixels, 0, pixels.Length);
            for (int y = 0; y < Height; ++y)
            {
                for (int x = 0; x < Width; ++x)
                {
                    int i = y * stride + x * 4;
                    float u = x / (float)Width;
                    float v = y / (float)Height;
                    float grime = Fbm(u, v * 1.5f, 11);
                    // 下の縁から上へ伸びる泥の染み（はねた泥が乾いた跡）
                    float mud = Math.Max(0, Fbm(u * 2, v * 0.5f, 23) - 0.42f) * 2.2f * v * v;
                    float shade = 0.82f + 0.25f * grime - 0.45f * Math.Min(mud, 1f);
                    // 黒い部分（文字・線）のかすれ：細かいノイズの高い所だけ黄色をのぞかせる
                    bool dark = pixels[i + 2] < 90;
                    float scratch = TiledNoise(x * 0.25f, y * 0.25f, 256, 47);
                    if (dark && scratch > 0.86f)
                    {
                        pixels[i + 2] = 200; pixels[i + 1] = 160; pixels[i] = 20;
                    }
                    pixels[i + 2] = (byte)Math.Min(255, pixels[i + 2] * shade);
                    pixels[i + 1] = (byte)Math.Min(255, pixels[i + 1] * shade);
                    pixels[i] = (byte)Math.Min(255, pixels[i] * (shade * 0.9f + 0.1f * grime));
                    pixels[i + 3] = 255;
                }
            }
            System.Runtime.InteropServices.Marshal.Copy(pixels, 0, data.Scan0, pixels.Length);
            bitmap.UnlockBits(data);
            bitmap.Save(path, ImageFormat.Png);
        }
    }
}
'@

Add-Type -TypeDefinition $source -ReferencedAssemblies System.Drawing
$root = Split-Path -Parent $PSScriptRoot
$output = Join-Path $root 'assets\texture\caution_tape.png'
[CautionTapeGenerator]::Generate($output)
Write-Host "作った画像: $output"
