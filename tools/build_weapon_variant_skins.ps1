# Generates 9 realistic military/tactical recolored weapon variant folders under packages/models/weapons/
# Auto-normalizes AC's dark base luminance per texture and applies muted, authentic military coatings.

Add-Type -ReferencedAssemblies System.Drawing -TypeDefinition @"
using System;
using System.Drawing;
using System.Drawing.Imaging;
using System.Runtime.InteropServices;

public static class WeaponSkinRecolor
{
    private static byte ClampByte(double v)
    {
        if (v <= 0.0) return 0;
        if (v >= 255.0) return 255;
        return (byte)Math.Round(v);
    }

    private static double Lerp(double a, double b, double t)
    {
        return a + (b - a) * t;
    }

    private static double Clamp01(double v)
    {
        return v < 0.0 ? 0.0 : (v > 1.0 ? 1.0 : v);
    }

    public static void Process(string srcPath, string dstPath, string style)
    {
        using (var src = new Bitmap(srcPath))
        {
            int w = src.Width;
            int h = src.Height;
            using (var bmp = new Bitmap(w, h, PixelFormat.Format24bppRgb))
            {
                using (var g = Graphics.FromImage(bmp))
                {
                    g.DrawImage(src, 0, 0, w, h);
                }

                var rect = new Rectangle(0, 0, w, h);
                var data = bmp.LockBits(rect, ImageLockMode.ReadWrite, PixelFormat.Format24bppRgb);
                int stride = Math.Abs(data.Stride);
                int totalBytes = stride * h;
                byte[] bytes = new byte[totalBytes];
                Marshal.Copy(data.Scan0, bytes, 0, totalBytes);

                // Pass 1: build luminance histogram of non-black texels so dark AC skins normalize cleanly
                int[] hist = new int[256];
                int nonBlackCount = 0;
                for (int y = 0; y < h; y++)
                {
                    int row = y * stride;
                    for (int x = 0; x < w; x++)
                    {
                        int idx = row + x * 3;
                        double l = 0.299 * bytes[idx + 2] + 0.587 * bytes[idx + 1] + 0.114 * bytes[idx];
                        int bin = (int)Math.Round(l);
                        if (bin >= 5)
                        {
                            hist[Math.Min(255, bin)]++;
                            nonBlackCount++;
                        }
                    }
                }

                double p92 = 0.28;
                if (nonBlackCount > 0)
                {
                    int target = (int)(nonBlackCount * 0.92);
                    int acc = 0;
                    for (int i = 5; i < 256; i++)
                    {
                        acc += hist[i];
                        if (acc >= target)
                        {
                            p92 = Math.Max(0.14, i / 255.0);
                            break;
                        }
                    }
                }

                // Pass 2: percentile-normalized luminance & material-masked realistic tactical finishes
                for (int y = 0; y < h; y++)
                {
                    int row = y * stride;
                    for (int x = 0; x < w; x++)
                    {
                        int idx = row + x * 3;
                        double b = bytes[idx] / 255.0;
                        double gr = bytes[idx + 1] / 255.0;
                        double r = bytes[idx + 2] / 255.0;

                        double lum = 0.299 * r + 0.587 * gr + 0.114 * b;
                        if (lum < 0.012) continue; // Keep pure UV background seam black

                        double nLum = Clamp01((lum - 0.012) / Math.Max(0.12, p92 - 0.012));
                        double tone = Math.Pow(nLum, 0.72);
                        double woodMask = Clamp01((r - b - 0.025) / 0.075) * Clamp01((r - gr + 0.005) / 0.045);

                        double nr = r, ng = gr, nb = b;

                        switch (style)
                        {
                            case "shotgun_slug":
                            {
                                // Matte carbon-black polymer furniture & dark parkerized steel with crisp bevel highlights
                                double hiEdge = Clamp01((nLum - 0.62) / 0.35);
                                double body = Lerp(0.11, 0.24, tone);
                                body = Lerp(body, 0.48, hiEdge);
                                double polymer = Lerp(0.08, 0.20, tone);
                                double baseV = Lerp(body, polymer, woodMask);
                                nr = baseV * 0.94;
                                ng = baseV * 0.97;
                                nb = baseV * 1.07 + hiEdge * 0.03;
                                break;
                            }
                            case "carbine_bolt":
                            {
                                // Authentic muted Military Olive-Drab / Ranger Foliage Green stock + parkerized steel
                                double odGain = 0.36 + 0.64 * tone;
                                double odR = 0.33 * odGain;
                                double odG = 0.40 * odGain;
                                double odB = 0.25 * odGain;

                                double metal = Lerp(0.16, 0.46, tone);
                                nr = Lerp(metal * 0.95, odR, woodMask);
                                ng = Lerp(metal * 0.98, odG, woodMask);
                                nb = Lerp(metal * 1.03, odB, woodMask);
                                break;
                            }
                            case "assault_tan":
                            {
                                // Authentic Coyote Tan / Magpul FDE body over dark matte charcoal hardware
                                double tanMask = Clamp01((nLum - 0.18) / 0.42);
                                double dark = Lerp(0.12, 0.26, tone);
                                double tanGain = 0.42 + 0.58 * tone;
                                nr = Lerp(dark, 0.64 * tanGain, tanMask);
                                ng = Lerp(dark, 0.56 * tanGain, tanMask);
                                nb = Lerp(dark * 1.03, 0.43 * tanGain, tanMask);
                                break;
                            }
                            case "subgun_crimson":
                            {
                                // 100% red-free Matte Tactical Tungsten / Brushed Titanium Two-Tone PDW
                                double upperMask = Clamp01((nLum - 0.34) / 0.34);
                                double lower = Lerp(0.11, 0.24, tone);
                                double upper = Lerp(0.32, 0.62, tone);
                                double v = Lerp(lower, upper, upperMask);
                                nr = v * 0.95;
                                ng = v * 0.99;
                                nb = v * 1.05;
                                break;
                            }
                            case "sniper_dmr":
                            {
                                // Matte Urban Tactical Grey / Stealth Steel
                                double recMask = Clamp01((nLum - 0.18) / 0.40);
                                double dark = Lerp(0.15, 0.30, tone);
                                double arc = 0.44 + 0.54 * tone;
                                nr = Lerp(dark, 0.54 * arc, recMask);
                                ng = Lerp(dark, 0.56 * arc, recMask);
                                nb = Lerp(dark * 1.03, 0.59 * arc, recMask);
                                break;
                            }
                            case "pistol_magnum":
                            {
                                // Brushed stainless steel / silver-chrome slide + dark textured grip
                                double slideMask = Clamp01((nLum - 0.24) / 0.36);
                                double grip = Lerp(0.10, 0.24, tone);
                                double chrome = Lerp(0.46, 0.90, tone);
                                nr = Lerp(grip, chrome * 0.96, slideMask);
                                ng = Lerp(grip, chrome * 0.99, slideMask);
                                nb = Lerp(grip * 1.04, chrome * 1.04, slideMask);
                                break;
                            }
                            case "pistol_gold":
                            {
                                // Tactical Burnt-Bronze Cerakote slide + dark matte charcoal polymer frame/grip
                                double bronzeMask = Clamp01((nLum - 0.22) / 0.36);
                                double grip = Lerp(0.10, 0.22, tone);
                                double brGain = 0.48 + 0.52 * tone;
                                nr = Lerp(grip, 0.58 * brGain, bronzeMask);
                                ng = Lerp(grip, 0.44 * brGain, bronzeMask);
                                nb = Lerp(grip * 1.03, 0.29 * brGain, bronzeMask);
                                break;
                            }
                            case "knife_tanto":
                            {
                                // Bead-blasted dark titanium / blued gun-steel blade over matte black polymer handle
                                double bladeMask = Clamp01((nLum - 0.20) / 0.38);
                                double hilt = Lerp(0.10, 0.22, tone);
                                double bGain = 0.45 + 0.55 * tone;
                                nr = Lerp(hilt, 0.36 * bGain, bladeMask);
                                ng = Lerp(hilt, 0.42 * bGain, bladeMask);
                                nb = Lerp(hilt * 1.03, 0.49 * bGain, bladeMask);
                                break;
                            }
                            case "grenade_impact":
                            {
                                // Dark parkerized ordnance body with stencil intact; recolor red stripes into muted ochre orange
                                double redStripe = Clamp01((r - b - 0.10) / 0.14) * Clamp01((r - gr * 1.18) / 0.12);
                                double hiCap = Clamp01((nLum - 0.58) / 0.36) * (1.0 - redStripe);
                                double baseSteel = Lerp(0.14, 0.36, tone);
                                double capV = Lerp(baseSteel, 0.52, hiCap);
                                double ochGain = 0.48 + 0.52 * tone;
                                nr = Lerp(capV * 0.96, 0.76 * ochGain, redStripe);
                                ng = Lerp(capV * 0.98, 0.42 * ochGain, redStripe);
                                nb = Lerp(capV * 1.02, 0.14 * ochGain, redStripe);
                                break;
                            }
                        }

                        bytes[idx]     = ClampByte(nb * 255.0);
                        bytes[idx + 1] = ClampByte(ng * 255.0);
                        bytes[idx + 2] = ClampByte(nr * 255.0);
                    }
                }

                Marshal.Copy(bytes, 0, data.Scan0, totalBytes);
                bmp.UnlockBits(data);

                ImageCodecInfo jpegCodec = null;
                foreach (var c in ImageCodecInfo.GetImageEncoders())
                {
                    if (c.MimeType == "image/jpeg") { jpegCodec = c; break; }
                }
                using (var encParams = new EncoderParameters(1))
                {
                    encParams.Param[0] = new EncoderParameter(Encoder.Quality, 94L);
                    bmp.Save(dstPath, jpegCodec, encParams);
                }
            }
        }
    }
}
"@

$WeaponsRoot = Join-Path (Get-Location) "packages\models\weapons"
$Variants = @(
    @{ Dir = "shotgun_slug";   Base = "shotgun" },
    @{ Dir = "carbine_bolt";   Base = "carbine" },
    @{ Dir = "assault_tan";    Base = "assault" },
    @{ Dir = "subgun_crimson"; Base = "subgun" },
    @{ Dir = "sniper_dmr";     Base = "sniper" },
    @{ Dir = "pistol_magnum";  Base = "pistol" },
    @{ Dir = "pistol_gold";    Base = "pistol" },
    @{ Dir = "knife_tanto";    Base = "knife" },
    @{ Dir = "grenade_impact"; Base = "grenade" }
)

foreach ($v in $Variants) {
    $baseDir = Join-Path $WeaponsRoot $v.Base
    $varDir  = Join-Path $WeaponsRoot $v.Dir
    New-Item -ItemType Directory -Force -Path $varDir | Out-Null

    $srcSkin = Join-Path $baseDir "skin_weapon.jpg"
    $dstSkin = Join-Path $varDir  "skin_weapon.jpg"
    [WeaponSkinRecolor]::Process($srcSkin, $dstSkin, $v.Dir)

    $baseCfg = Get-Content (Join-Path $baseDir "md3.cfg")
    $outLines = New-Object System.Collections.Generic.List[string]
    $outLines.Add("md3load ../$($v.Base)/tris_high.md3")
    $outLines.Add("md3skin weapon skin_weapon.jpg")
    $outLines.Add("md3skin hands ../knife/skin_hands.jpg")
    foreach ($line in $baseCfg) {
        $t = $line.Trim()
        if ($t -match '^md3anim\s' -or $t -match '^md3emit\s') {
            $outLines.Add($t)
        }
    }
    $cfgPath = Join-Path $varDir "md3.cfg"
    [System.IO.File]::WriteAllLines($cfgPath, $outLines.ToArray(), [System.Text.UTF8Encoding]::new($false))
    Write-Host "Generated $($v.Dir): skin=$((Get-Item $dstSkin).Length)B, cfg=$((Get-Item $cfgPath).Length)B"
}
