/*
 * Gf1Engine.cs - Native C# Panasonic Lumix DMC-GF1 Venus Engine HD ISP Engine,
 * GF1LOOKS.BIN codec, fast LockBits renderer, and .cube / .xmp hardware fitter.
 */
using System;
using System.Collections.Generic;
using System.Drawing;
using System.Drawing.Imaging;
using System.Globalization;
using System.IO;
using System.Runtime.InteropServices;
using System.Text;
using System.Text.RegularExpressions;

namespace GF1FilmStudio
{
    public class Gf1StdRef
    {
        public int[] ToneWidths = new int[] { 7,7,8,8,8,8,8,8,8,8,8,8,8,8,8,8,8,8,8,8,8,9,9,10,10,11,11,12 };
        public int[] ToneDeltas = new int[] { 24,20,30,28,24,22,20,18,16,16,14,14,13,12,12,11,11,10,10,9,9,16,14,22,18,32,26,41 };
        public short[] MatDay   = new short[] { 40, 40, 84, 84, 64, 64, 64, 64 };
        public short[] MatWarm  = new short[] { 40, 40, 84, 84, 64, 64, 64, 64 };
        public sbyte[] HueDayA  = new sbyte[12];
        public sbyte[] HueDayB  = new sbyte[12];
        public sbyte[] HueWarmA = new sbyte[12];
        public sbyte[] HueWarmB = new sbyte[12];
    }

    public class Gf1Look
    {
        public ushort Id;
        public byte Group;
        public byte Flags;
        public byte[] Meta = new byte[4];
        public string Brand = "Custom";
        public string Name = "Film";
        public byte[] CanisterPal = new byte[8];
        public int[] ToneWidths = new int[28];
        public int[] ToneDeltas = new int[28];
        public short[] MatDay = new short[8];
        public short[] MatWarm = new short[8];
        public sbyte[] HueDayA = new sbyte[12];
        public sbyte[] HueDayB = new sbyte[12];
        public sbyte[] HueWarmA = new sbyte[12];
        public sbyte[] HueWarmB = new sbyte[12];
        public string Label1 = "FILM";
        public string Label2 = "";
        public bool Modified;

        public Gf1Look Clone()
        {
            return new Gf1Look
            {
                Id = Id, Group = Group, Flags = Flags,
                Meta = (byte[])Meta.Clone(),
                Brand = Brand, Name = Name,
                CanisterPal = (byte[])CanisterPal.Clone(),
                ToneWidths = (int[])ToneWidths.Clone(),
                ToneDeltas = (int[])ToneDeltas.Clone(),
                MatDay = (short[])MatDay.Clone(),
                MatWarm = (short[])MatWarm.Clone(),
                HueDayA = (sbyte[])HueDayA.Clone(),
                HueDayB = (sbyte[])HueDayB.Clone(),
                HueWarmA = (sbyte[])HueWarmA.Clone(),
                HueWarmB = (sbyte[])HueWarmB.Clone(),
                Label1 = Label1, Label2 = Label2,
                Modified = Modified
            };
        }
    }

    public struct SectorInfo
    {
        public int Idx;
        public string Name;
        public int Deg;
        public Color Color;
        public SectorInfo(int i, string n, int d, int rgb)
        {
            Idx = i; Name = n; Deg = d;
            Color = Color.FromArgb((rgb >> 16) & 0xFF, (rgb >> 8) & 0xFF, rgb & 0xFF);
        }
    }

    public class ToneParams
    {
        public double Exposure = 0;
        public double Contrast = 1.0;
        public double Pivot = 0.45;
        public double Blacks = 0;
        public double Shadows = 0;
        public double Midtones = 1.0;
        public double Highlights = 0;
        public double Whites = 1.0;
        public double[] Knots;
    }

    public class ColourParams
    {
        public bool Mono = false;
        public double Sat = 100;
        public double Hue = 0;
        public double Warmth = 0;
        public double Tint = 0;
        public double CrPos = 100;
        public double CrNeg = 100;
        public double CbPos = 100;
        public double CbNeg = 100;
        public double CrossRB = 0;
        public double CrossBR = 0;
    }

    public class ParsedImport
    {
        public string Filename;
        public string Kind;
        public string Title;
        public Func<double, double, double, double[]> EvalRgb;
    }

    public class FitResult
    {
        public int[] ToneWidths;
        public int[] ToneDeltas;
        public short[] MatDay;
        public short[] MatWarm;
        public sbyte[] HueDayA;
        public sbyte[] HueDayB;
        public sbyte[] HueWarmA;
        public sbyte[] HueWarmB;
        public bool IsMono;
        public double Rms;
        public int MatchPct;
    }

    public class HistData
    {
        public int[] R = new int[64];
        public int[] G = new int[64];
        public int[] B = new int[64];
    }

    public static class Gf1Engine
    {
        public const uint MAGIC = 0x4B314647u; // "GF1K" LE
        public const int REC_SIZE = 256;
        public const int MAX_SLOTS = 63;

        public static readonly Gf1StdRef StdRef = new Gf1StdRef();

        // 12 hardware colour sectors verified on real Lumix DMC-GF1 Venus Engine HD:
        //   center angle_k = 30*k + 15 deg in BT.601 (Cb, Cr) plane
        //   A[k]: chroma gain = (64 + A[k]) / 64  (A=-64 -> 0% chroma / grey)
        //   B[k]: hue shift   = -B[k] * 0.55 deg  (+B = Clockwise/Yellow, -B = CCW/Teal)
        public static readonly SectorInfo[] Sectors = new SectorInfo[]
        {
            new SectorInfo(0,  "Indigo",  15,  0x4F46E5),
            new SectorInfo(1,  "Magenta", 45,  0xD946EF),
            new SectorInfo(2,  "Rose",    75,  0xF43F5E),
            new SectorInfo(3,  "Red",     105, 0xEF4444),
            new SectorInfo(4,  "Orange",  135, 0xF97316),
            new SectorInfo(5,  "Yellow",  165, 0xEAB308),
            new SectorInfo(6,  "Lime",    195, 0x84CC16),
            new SectorInfo(7,  "Green",   225, 0x22C55E),
            new SectorInfo(8,  "Teal",    255, 0x14B8A6),
            new SectorInfo(9,  "Cyan",    285, 0x06B6D4),
            new SectorInfo(10, "Sky",     315, 0x0EA5E9),
            new SectorInfo(11, "Blue",    345, 0x3B82F6),
        };

        private static readonly uint[] CrcTable = new uint[256];
        private static double[] _stdXs, _stdYs, _stdUx, _stdUy;

        static Gf1Engine()
        {
            for (uint i = 0; i < 256; i++)
            {
                uint c = i;
                for (int k = 0; k < 8; k++) c = (c & 1u) != 0 ? (0xEDB88320u ^ (c >> 1)) : (c >> 1);
                CrcTable[i] = c;
            }
            RebuildStdToneCache();
        }

        public static void LoadStdRefJson(string json)
        {
            if (string.IsNullOrEmpty(json)) return;
            Action<string, Action<int[]>> parseArr = (key, setter) =>
            {
                var m = Regex.Match(json, "\"" + key + "\"\\s*:\\s*\\[([^\\]]+)\\]");
                if (!m.Success) return;
                var parts = m.Groups[1].Value.Split(',');
                var vals = new int[parts.Length];
                for (int i = 0; i < parts.Length; i++)
                    vals[i] = int.Parse(parts[i].Trim(), CultureInfo.InvariantCulture);
                setter(vals);
            };
            parseArr("toneWidths", a => { if (a.Length == 28) StdRef.ToneWidths = a; });
            parseArr("toneDeltas", a => { if (a.Length == 28) StdRef.ToneDeltas = a; });
            parseArr("matDay", a => { if (a.Length == 8) for (int i = 0; i < 8; i++) StdRef.MatDay[i] = (short)a[i]; });
            parseArr("matWarm", a => { if (a.Length == 8) for (int i = 0; i < 8; i++) StdRef.MatWarm[i] = (short)a[i]; });
            parseArr("hueDayA", a => { if (a.Length == 12) for (int i = 0; i < 12; i++) StdRef.HueDayA[i] = (sbyte)a[i]; });
            parseArr("hueDayB", a => { if (a.Length == 12) for (int i = 0; i < 12; i++) StdRef.HueDayB[i] = (sbyte)a[i]; });
            parseArr("hueWarmA", a => { if (a.Length == 12) for (int i = 0; i < 12; i++) StdRef.HueWarmA[i] = (sbyte)a[i]; });
            parseArr("hueWarmB", a => { if (a.Length == 12) for (int i = 0; i < 12; i++) StdRef.HueWarmB[i] = (sbyte)a[i]; });
            RebuildStdToneCache();
        }

        private static void RebuildStdToneCache()
        {
            DecodeTone(StdRef.ToneWidths, StdRef.ToneDeltas, out _stdXs, out _stdYs);
            var ux = new List<double> { _stdXs[0] };
            var uy = new List<double> { _stdYs[0] };
            for (int i = 1; i < _stdXs.Length; i++)
            {
                if (_stdYs[i] > uy[uy.Count - 1]) { ux.Add(_stdXs[i]); uy.Add(_stdYs[i]); }
            }
            _stdUx = ux.ToArray();
            _stdUy = uy.ToArray();
        }

        public static double StdToneFwd(double x) { return Interp1(x, _stdXs, _stdYs); }
        public static double StdToneInv(double y) { return Interp1(y, _stdUy, _stdUx); }

        public static double Clamp(double v, double lo, double hi) { return v < lo ? lo : v > hi ? hi : v; }
        public static int ClampInt(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

        public static uint Crc32(byte[] data, int offset, int count)
        {
            uint c = 0xFFFFFFFFu;
            for (int i = 0; i < count; i++)
                c = CrcTable[(c ^ data[offset + i]) & 0xFFu] ^ (c >> 8);
            return c ^ 0xFFFFFFFFu;
        }

        public static uint Fnv1a32(byte[] data, int offset, int count)
        {
            uint h = 0x811C9DC5u;
            for (int i = 0; i < count; i++)
            {
                h ^= data[offset + i];
                unchecked { h *= 0x01000193u; }
            }
            return h;
        }

        public static double Interp1(double x, double[] xs, double[] ys)
        {
            if (x <= xs[0]) return ys[0];
            int last = xs.Length - 1;
            if (x >= xs[last]) return ys[last];
            int lo = 0, hi = last;
            while (lo + 1 < hi)
            {
                int mid = (lo + hi) >> 1;
                if (xs[mid] <= x) lo = mid; else hi = mid;
            }
            double dx = xs[hi] - xs[lo];
            return dx == 0 ? ys[lo] : ys[lo] + (ys[hi] - ys[lo]) * (x - xs[lo]) / dx;
        }

        public static void DecodeTone(int[] widths, int[] deltas, out double[] xs, out double[] ys)
        {
            xs = new double[29]; ys = new double[29];
            double ax = 0, ay = 0;
            for (int i = 0; i < 28; i++)
            {
                ax += (1 << widths[i]);
                ay += deltas[i];
                xs[i + 1] = ax / 16384.0;
                ys[i + 1] = ay / 512.0;
            }
        }

        public static int[] EncodeTone(Func<double, double> fn, int[] widths)
        {
            int[] w = widths ?? StdRef.ToneWidths;
            double[] xs = new double[29];
            for (int i = 0; i < 28; i++) xs[i + 1] = xs[i] + (1 << w[i]);
            int[] deltas = new int[28];
            int acc = 0;
            for (int i = 0; i < 28; i++)
            {
                int target = (int)Math.Round(Clamp(fn(xs[i + 1] / 16384.0), 0.0, 1.0) * 512.0);
                int d = ClampInt(target - acc, 0, 512 - acc);
                deltas[i] = d;
                acc += d;
            }
            return deltas;
        }

        public static bool IsMono(Gf1Look s)
        {
            return s.MatDay[4] == 0 && s.MatDay[5] == 0 && s.MatDay[6] == 0 && s.MatDay[7] == 0;
        }

        public static Gf1Look MakeNeutralLook(int id, string brand, string name, string l1, string l2)
        {
            return new Gf1Look
            {
                Id = (ushort)id,
                Brand = brand, Name = name, Label1 = l1, Label2 = l2,
                ToneWidths = (int[])StdRef.ToneWidths.Clone(),
                ToneDeltas = (int[])StdRef.ToneDeltas.Clone(),
                MatDay = (short[])StdRef.MatDay.Clone(),
                MatWarm = (short[])StdRef.MatWarm.Clone(),
                HueDayA = (sbyte[])StdRef.HueDayA.Clone(),
                HueDayB = (sbyte[])StdRef.HueDayB.Clone(),
                HueWarmA = (sbyte[])StdRef.HueWarmA.Clone(),
                HueWarmB = (sbyte[])StdRef.HueWarmB.Clone(),
            };
        }

        // ---- Binary GF1LOOKS.BIN Parse & Pack ----
        private static string ReadCStr(byte[] buf, int off, int maxLen)
        {
            var sb = new StringBuilder();
            for (int i = 0; i < maxLen; i++)
            {
                byte b = buf[off + i];
                if (b == 0) break;
                if (b >= 32 && b < 127) sb.Append((char)b);
            }
            return sb.ToString();
        }

        private static void WriteCStr(byte[] buf, int off, int maxLen, string s)
        {
            string c = s ?? "";
            int n = Math.Min(c.Length, maxLen - 1);
            for (int i = 0; i < maxLen; i++)
                buf[off + i] = i < n ? (byte)(c[i] & 0x7F) : (byte)0;
        }

        public static List<Gf1Look> ParseLooksBin(byte[] data)
        {
            if (data == null || data.Length < 32) throw new Exception("File too small to be GF1LOOKS.BIN");
            uint magic = BitConverter.ToUInt32(data, 0);
            ushort recSize = BitConverter.ToUInt16(data, 6);
            uint count = BitConverter.ToUInt32(data, 8);
            uint hdrCrc = BitConverter.ToUInt32(data, 12);
            uint hdrFnv = BitConverter.ToUInt32(data, 16);
            if (magic != MAGIC) throw new Exception("Invalid magic (expected GF1K)");
            if (recSize != REC_SIZE) throw new Exception("Unsupported record size: " + recSize);
            if (32 + count * REC_SIZE != data.Length) throw new Exception("File length mismatch");
            if (Crc32(data, 32, data.Length - 32) != hdrCrc || Fnv1a32(data, 32, data.Length - 32) != hdrFnv)
                throw new Exception("GF1LOOKS.BIN checksum mismatch (CRC32/FNV1a)");

            var list = new List<Gf1Look>((int)count);
            for (int i = 0; i < count; i++)
            {
                int b = 32 + i * REC_SIZE;
                var lk = new Gf1Look
                {
                    Id = BitConverter.ToUInt16(data, b + 0),
                    Group = data[b + 2],
                    Flags = data[b + 3],
                    Brand = ReadCStr(data, b + 0x08, 16),
                    Name = ReadCStr(data, b + 0x18, 32),
                    Label1 = ReadCStr(data, b + 0xD8, 16),
                    Label2 = ReadCStr(data, b + 0xE8, 16),
                };
                Buffer.BlockCopy(data, b + 4, lk.Meta, 0, 4);
                Buffer.BlockCopy(data, b + 0x38, lk.CanisterPal, 0, 8);
                for (int k = 0; k < 14; k++)
                {
                    byte nib = data[b + 0x40 + k];
                    lk.ToneWidths[2 * k] = nib & 0xF;
                    lk.ToneWidths[2 * k + 1] = (nib >> 4) & 0xF;
                }
                for (int k = 0; k < 28; k++)
                    lk.ToneDeltas[k] = BitConverter.ToUInt16(data, b + 0x4E + k * 2);
                for (int k = 0; k < 8; k++)
                {
                    lk.MatDay[k] = BitConverter.ToInt16(data, b + 0x88 + k * 2);
                    lk.MatWarm[k] = BitConverter.ToInt16(data, b + 0x98 + k * 2);
                }
                for (int k = 0; k < 12; k++)
                {
                    lk.HueDayA[k] = unchecked((sbyte)data[b + 0xA8 + k]);
                    lk.HueDayB[k] = unchecked((sbyte)data[b + 0xB4 + k]);
                    lk.HueWarmA[k] = unchecked((sbyte)data[b + 0xC0 + k]);
                    lk.HueWarmB[k] = unchecked((sbyte)data[b + 0xCC + k]);
                }
                list.Add(lk);
            }
            return list;
        }

        public static byte[] PackLooksBin(IList<Gf1Look> slots, out uint outCrc, out uint outFnv)
        {
            int count = Math.Min(MAX_SLOTS, slots.Count);
            byte[] buf = new byte[32 + count * REC_SIZE];
            for (int i = 0; i < count; i++)
            {
                var s = slots[i];
                int b = 32 + i * REC_SIZE;
                Buffer.BlockCopy(BitConverter.GetBytes(s.Id), 0, buf, b, 2);
                buf[b + 2] = s.Group;
                buf[b + 3] = s.Flags;
                Buffer.BlockCopy(s.Meta, 0, buf, b + 4, 4);
                WriteCStr(buf, b + 0x08, 16, string.IsNullOrEmpty(s.Brand) ? "Custom" : s.Brand);
                WriteCStr(buf, b + 0x18, 32, string.IsNullOrEmpty(s.Name) ? ("Look " + (i + 1)) : s.Name);
                Buffer.BlockCopy(s.CanisterPal, 0, buf, b + 0x38, 8);

                for (int k = 0; k < 14; k++)
                    buf[b + 0x40 + k] = (byte)((s.ToneWidths[2 * k] & 0xF) | ((s.ToneWidths[2 * k + 1] & 0xF) << 4));
                int acc = 0;
                for (int k = 0; k < 28; k++)
                {
                    ushort d = (ushort)ClampInt(s.ToneDeltas[k], 0, 512 - acc);
                    Buffer.BlockCopy(BitConverter.GetBytes(d), 0, buf, b + 0x4E + k * 2, 2);
                    acc += d;
                }
                for (int k = 0; k < 8; k++)
                {
                    short md = (short)ClampInt(s.MatDay[k], -512, 512);
                    short mw = (short)ClampInt(s.MatWarm[k], -512, 512);
                    Buffer.BlockCopy(BitConverter.GetBytes(md), 0, buf, b + 0x88 + k * 2, 2);
                    Buffer.BlockCopy(BitConverter.GetBytes(mw), 0, buf, b + 0x98 + k * 2, 2);
                }
                for (int k = 0; k < 12; k++)
                {
                    buf[b + 0xA8 + k] = unchecked((byte)(sbyte)ClampInt(s.HueDayA[k], -64, 96));
                    buf[b + 0xB4 + k] = unchecked((byte)(sbyte)ClampInt(s.HueDayB[k], -64, 64));
                    buf[b + 0xC0 + k] = unchecked((byte)(sbyte)ClampInt(s.HueWarmA[k], -64, 96));
                    buf[b + 0xCC + k] = unchecked((byte)(sbyte)ClampInt(s.HueWarmB[k], -64, 64));
                }
                WriteCStr(buf, b + 0xD8, 16, s.Label1);
                WriteCStr(buf, b + 0xE8, 16, s.Label2);
            }
            outCrc = Crc32(buf, 32, buf.Length - 32);
            outFnv = Fnv1a32(buf, 32, buf.Length - 32);
            Buffer.BlockCopy(BitConverter.GetBytes(MAGIC), 0, buf, 0, 4);
            Buffer.BlockCopy(BitConverter.GetBytes((ushort)1), 0, buf, 4, 2);
            Buffer.BlockCopy(BitConverter.GetBytes((ushort)REC_SIZE), 0, buf, 6, 2);
            Buffer.BlockCopy(BitConverter.GetBytes((uint)count), 0, buf, 8, 4);
            Buffer.BlockCopy(BitConverter.GetBytes(outCrc), 0, buf, 12, 4);
            Buffer.BlockCopy(BitConverter.GetBytes(outFnv), 0, buf, 16, 4);
            return buf;
        }

        // ---- Exact GF1 Matrix Algebra ----
        private static double[,] Mat8To2x2(double[] m, int half)
        {
            double cCr = m[half], cCb = m[2 + half], gCr = m[4 + half], gCb = m[6 + half];
            double ar = gCr / 128.0, ab = -ar * (cCr / 256.0);
            double bb = gCb / 128.0, br = -bb * (cCb / 256.0);
            return new double[,] { { bb, br }, { ab, ar } };
        }

        private static double[,] Inv2x2(double[,] M)
        {
            double det = M[0, 0] * M[1, 1] - M[0, 1] * M[1, 0];
            if (Math.Abs(det) < 1e-6) return new double[2, 2];
            return new double[,] { { M[1, 1] / det, -M[0, 1] / det }, { -M[1, 0] / det, M[0, 0] / det } };
        }

        private static double[,] Mul2x2(double[,] A, double[,] B)
        {
            return new double[,]
            {
                { A[0,0]*B[0,0] + A[0,1]*B[1,0], A[0,0]*B[0,1] + A[0,1]*B[1,1] },
                { A[1,0]*B[0,0] + A[1,1]*B[1,0], A[1,0]*B[0,1] + A[1,1]*B[1,1] },
            };
        }

        public static short[] ComposeGf1Matrix(double[,] Fpos, double[,] Fneg, short[] stdMat)
        {
            double[] dm = new double[8];
            for (int i = 0; i < 8; i++) dm[i] = stdMat[i];
            short[] outM = new short[8];
            for (int half = 0; half < 2; half++)
            {
                var F = half == 0 ? Fpos : Fneg;
                if (Math.Abs(F[0, 0]) + Math.Abs(F[0, 1]) + Math.Abs(F[1, 0]) + Math.Abs(F[1, 1]) < 1e-5)
                    continue;
                var Mnew = Mul2x2(F, Mat8To2x2(dm, half));
                double bpb = Mnew[0, 0], bpr = Mnew[0, 1];
                double apb = Mnew[1, 0], apr = Mnew[1, 1];
                outM[half]     = (short)ClampInt((int)Math.Round(-(apb / Math.Max(apr, 0.05)) * 256.0), -128, 128);
                outM[2 + half] = (short)ClampInt((int)Math.Round(-(bpr / Math.Max(bpb, 0.05)) * 256.0), -128, 128);
                outM[4 + half] = (short)ClampInt((int)Math.Round(apr * 128.0), 0, 200);
                outM[6 + half] = (short)ClampInt((int)Math.Round(bpb * 128.0), 0, 200);
            }
            return outM;
        }

        public static Func<double, double> ShapeToneCurve(ToneParams p, Func<double, double> baseFn)
        {
            Func<double, double> bf = baseFn ?? StdToneFwd;
            double evGain = Math.Pow(2.0, p.Exposure * 0.55);
            double[] kx = null;
            if (p.Knots != null && p.Knots.Length >= 2)
            {
                kx = new double[p.Knots.Length];
                for (int i = 0; i < kx.Length; i++) kx[i] = (double)i / (kx.Length - 1);
            }
            return xSensor =>
            {
                double y = Clamp(bf(xSensor), 0.0, 1.0);
                if (Math.Abs(p.Exposure) > 1e-4) y = Clamp(y * evGain, 0.0, 1.0);
                if (Math.Abs(p.Midtones - 1.0) > 1e-4 && y > 0) y = Math.Pow(y, 1.0 / p.Midtones);
                if (Math.Abs(p.Contrast - 1.0) > 1e-4)
                {
                    y = y < p.Pivot
                        ? p.Pivot * Math.Pow(Math.Max(y, 1e-6) / p.Pivot, p.Contrast)
                        : 1.0 - (1.0 - p.Pivot) * Math.Pow(Math.Max(1.0 - y, 0.0) / (1.0 - p.Pivot), p.Contrast);
                }
                if (Math.Abs(p.Shadows) > 1e-4 && y < 0.35)
                    y = 0.35 * Math.Pow(Math.Max(y, 1e-6) / 0.35, Math.Pow(2.0, -p.Shadows * 0.65));
                if (Math.Abs(p.Highlights) > 1e-4 && y > 0.58)
                {
                    double t = (y - 0.58) / 0.42;
                    y = 0.58 + 0.42 * (t + p.Highlights * 0.35 * t * (1.0 - t) * (1.0 - t) * 2.2);
                }
                y = p.Blacks + (p.Whites - p.Blacks) * y;
                if (kx != null) y += Interp1(Clamp(y, 0.0, 1.0), kx, p.Knots);
                return Clamp(y, 0.0, 1.0);
            };
        }

        public static short[] BuildMatrixFromControls(ColourParams c, short[] baseMat)
        {
            if (c.Mono) return new short[8];
            double sat = c.Sat / 100.0;
            double rad = c.Hue * Math.PI / 180.0;
            double cs = Math.Cos(rad), sn = Math.Sin(rad);
            double warm = c.Warmth / 100.0, tint = c.Tint / 100.0;
            double gCbP = sat * (c.CbPos / 100.0) * (1.0 - warm * 0.25) * (1.0 + tint * 0.12);
            double gCbN = sat * (c.CbNeg / 100.0) * (1.0 + warm * 0.28) * (1.0 - tint * 0.12);
            double gCrP = sat * (c.CrPos / 100.0) * (1.0 + warm * 0.28) * (1.0 + tint * 0.22);
            double gCrN = sat * (c.CrNeg / 100.0) * (1.0 - warm * 0.22) * (1.0 - tint * 0.25);
            double xrb = c.CrossRB / 100.0, xbr = c.CrossBR / 100.0;

            var Fpos = new double[,] {
                { gCbP * (cs + xbr * 0.4), gCbP * (-sn + xbr * 0.5) },
                { gCrP * (sn + xrb * 0.5), gCrP * (cs + xrb * 0.4) }
            };
            var Fneg = new double[,] {
                { gCbN * (cs + xbr * 0.4), gCbN * (-sn + xbr * 0.5) },
                { gCrN * (sn + xrb * 0.5), gCrN * (cs + xrb * 0.4) }
            };
            return ComposeGf1Matrix(Fpos, Fneg, baseMat);
        }

        public static double[] BuildToneLut256(Gf1Look slot)
        {
            double[] xs, ys;
            DecodeTone(slot.ToneWidths, slot.ToneDeltas, out xs, out ys);
            double[] lut = new double[256];
            for (int i = 0; i < 256; i++)
                lut[i] = Clamp(Interp1(StdToneInv(i / 255.0), xs, ys), 0.0, 1.0);
            return lut;
        }

        // ---- Fast Native LockBits Image Grading (BGRA 32bpp -> BGRA 32bpp) ----
        public static HistData RenderPreview(byte[] srcBgra, byte[] dstBgra, int width, int height,
            Gf1Look slot, double warmBlend, double splitRatio, double[] lumaOffsets)
        {
            double[] toneLut = BuildToneLut256(slot);
            bool mono = IsMono(slot);

            double[] mAct = new double[8], mStd = new double[8];
            for (int k = 0; k < 8; k++)
            {
                mAct[k] = slot.MatDay[k] * (1.0 - warmBlend) + slot.MatWarm[k] * warmBlend;
                mStd[k] = StdRef.MatDay[k] * (1.0 - warmBlend) + StdRef.MatWarm[k] * warmBlend;
            }
            var F0 = mono ? new double[2, 2] : Mul2x2(Mat8To2x2(mAct, 0), Inv2x2(Mat8To2x2(mStd, 0)));
            var F1 = mono ? new double[2, 2] : Mul2x2(Mat8To2x2(mAct, 1), Inv2x2(Mat8To2x2(mStd, 1)));
            double f0_00 = F0[0,0], f0_01 = F0[0,1], f0_10 = F0[1,0], f0_11 = F0[1,1];
            double f1_00 = F1[0,0], f1_01 = F1[0,1], f1_10 = F1[1,0], f1_11 = F1[1,1];

            double[] dSat = new double[12], dHueRad = new double[12];
            for (int k = 0; k < 12; k++)
            {
                double aAct = slot.HueDayA[k] * (1.0 - warmBlend) + slot.HueWarmA[k] * warmBlend;
                double aStd = StdRef.HueDayA[k] * (1.0 - warmBlend) + StdRef.HueWarmA[k] * warmBlend;
                double bAct = slot.HueDayB[k] * (1.0 - warmBlend) + slot.HueWarmB[k] * warmBlend;
                double bStd = StdRef.HueDayB[k] * (1.0 - warmBlend) + StdRef.HueWarmB[k] * warmBlend;
                // Hardware-calibrated on real GF1: A=-64 -> 0% chroma; +B rotates Clockwise (-angle)
                dSat[k] = Clamp((1.0 + aAct / 64.0) / Math.Max(0.15, 1.0 + aStd / 64.0), 0.0, 2.4);
                dHueRad[k] = -(bAct - bStd) * 0.55 * (Math.PI / 180.0);
            }

            var hist = new HistData();
            int splitCol = (int)(width * splitRatio);
            const double TWO_PI = Math.PI * 2.0;
            const double INV_255 = 1.0 / 255.0;

            for (int y = 0; y < height; y++)
            {
                int row = y * width * 4;
                for (int x = 0; x < width; x++)
                {
                    int p = row + x * 4;
                    byte b0 = srcBgra[p], g0 = srcBgra[p + 1], r0 = srcBgra[p + 2];
                    if (x < splitCol)
                    {
                        dstBgra[p] = b0; dstBgra[p + 1] = g0; dstBgra[p + 2] = r0; dstBgra[p + 3] = 255;
                        continue;
                    }

                    double yIn = 0.299 * r0 + 0.587 * g0 + 0.114 * b0;
                    int yi = (int)(yIn + 0.5);
                    if (yi < 0) yi = 0; else if (yi > 255) yi = 255;
                    double yOut = toneLut[yi];

                    if (mono)
                    {
                        int v = (int)(yOut * 255.0 + 0.5);
                        if (v < 0) v = 0; else if (v > 255) v = 255;
                        byte vb = (byte)v;
                        dstBgra[p] = vb; dstBgra[p + 1] = vb; dstBgra[p + 2] = vb; dstBgra[p + 3] = 255;
                        int h64 = v >> 2;
                        hist.R[h64]++; hist.G[h64]++; hist.B[h64]++;
                        continue;
                    }

                    double yN = yIn * INV_255;
                    double cb = (b0 * INV_255 - yN) / 1.772;
                    double cr = (r0 * INV_255 - yN) / 1.402;

                    double cb1 = cb >= 0 ? (f0_00 * cb + f0_01 * cr) : (f1_00 * cb + f1_01 * cr);
                    double cr1 = cr >= 0 ? (f0_10 * cb + f0_11 * cr) : (f1_10 * cb + f1_11 * cr);

                    double ch = Math.Sqrt(cb1 * cb1 + cr1 * cr1);
                    double yFinal = yOut;
                    if (ch > 0.002)
                    {
                        double ang = Math.Atan2(cr1, cb1);
                        if (ang < 0) ang += TWO_PI;
                        double shifted = ang - (15.0 * Math.PI / 180.0);
                        if (shifted < 0) shifted += TWO_PI;
                        double pos = (shifted / TWO_PI) * 12.0;
                        int i0 = (int)pos;
                        if (i0 >= 12) i0 = 0;
                        int i1 = (i0 + 1) % 12;
                        double frac = pos - (int)pos;
                        double sc = dSat[i0] * (1.0 - frac) + dSat[i1] * frac;
                        double dh = dHueRad[i0] * (1.0 - frac) + dHueRad[i1] * frac;
                        double ang2 = ang + dh;
                        double ch2 = ch * sc;
                        cb1 = ch2 * Math.Cos(ang2);
                        cr1 = ch2 * Math.Sin(ang2);
                        if (lumaOffsets != null)
                        {
                            double lb = lumaOffsets[i0] * (1.0 - frac) + lumaOffsets[i1] * frac;
                            if (lb != 0) yFinal = Clamp(yFinal + lb * Math.Min(ch * 1.8, 0.35), 0.0, 1.0);
                        }
                    }

                    double rf = yFinal + 1.402 * cr1;
                    double bf = yFinal + 1.772 * cb1;
                    double gf = (yFinal - 0.299 * rf - 0.114 * bf) / 0.587;
                    int ri = ClampInt((int)(rf * 255.0 + 0.5), 0, 255);
                    int gi = ClampInt((int)(gf * 255.0 + 0.5), 0, 255);
                    int bi = ClampInt((int)(bf * 255.0 + 0.5), 0, 255);
                    dstBgra[p] = (byte)bi; dstBgra[p + 1] = (byte)gi; dstBgra[p + 2] = (byte)ri; dstBgra[p + 3] = 255;
                    hist.R[ri >> 2]++; hist.G[gi >> 2]++; hist.B[bi >> 2]++;
                }
            }
            return hist;
        }

        // ---- Generic RGB Function -> Exact GF1 Hardware Fitter (.cube & .xmp) ----
        private static double[] Solve3x3(double[,] A, double[] b)
        {
            double[,] M = new double[3, 4];
            for (int i = 0; i < 3; i++) { for (int j = 0; j < 3; j++) M[i, j] = A[i, j]; M[i, 3] = b[i]; }
            for (int col = 0; col < 3; col++)
            {
                int piv = col;
                for (int r = col + 1; r < 3; r++) if (Math.Abs(M[r, col]) > Math.Abs(M[piv, col])) piv = r;
                for (int j = 0; j < 4; j++) { double t = M[col, j]; M[col, j] = M[piv, j]; M[piv, j] = t; }
                double d = M[col, col];
                if (Math.Abs(d) < 1e-10) return new double[] { 1, 0, 0 };
                for (int j = col; j < 4; j++) M[col, j] /= d;
                for (int r = 0; r < 3; r++)
                {
                    if (r == col) continue;
                    double f = M[r, col];
                    for (int j = col; j < 4; j++) M[r, j] -= f * M[col, j];
                }
            }
            return new double[] { M[0, 3], M[1, 3], M[2, 3] };
        }

        private static void RgbToYcc(double r, double g, double b, out double y, out double cb, out double cr)
        {
            y = 0.299 * r + 0.587 * g + 0.114 * b;
            cb = (b - y) / 1.772;
            cr = (r - y) / 1.402;
        }

        public static FitResult FitRgbFnToGf1(Func<double, double, double, double[]> fnRgb, double strength)
        {
            Func<double, double, double, double[]> eval = (r, g, b) =>
            {
                var o = fnRgb(r, g, b);
                if (strength >= 0.999) return o;
                return new double[] { r + (o[0] - r) * strength, g + (o[1] - g) * strength, b + (o[2] - b) * strength };
            };

            double[] greys = new double[129], gy = new double[129];
            for (int i = 0; i <= 128; i++)
            {
                double v = i / 128.0;
                greys[i] = v;
                var o = eval(v, v, v);
                gy[i] = Clamp(0.299 * o[0] + 0.587 * o[1] + 0.114 * o[2], 0.0, 1.0);
                if (i > 0 && gy[i] < gy[i - 1]) gy[i] = gy[i - 1];
            }
            int[] toneDeltas = EncodeTone(x => Interp1(StdToneFwd(x), greys, gy), StdRef.ToneWidths);

            double[,] A = new double[3, 3];
            double[] bb = new double[3], br = new double[3];
            double maxOutCh = 0;
            double[] ys = { 0.28, 0.50, 0.72 }, rs = { 0.12, 0.24, 0.36 };
            foreach (double y in ys)
            foreach (double radSc in rs)
            for (int deg = 0; deg < 360; deg += 10)
            {
                double rad = deg * Math.PI / 180.0;
                double cbIn = radSc * Math.Cos(rad), crIn = radSc * Math.Sin(rad);
                double r = y + 1.402 * crIn, b = y + 1.772 * cbIn;
                double g = (y - 0.299 * r - 0.114 * b) / 0.587;
                if (r < 0.02 || r > 0.98 || g < 0.02 || g > 0.98 || b < 0.02 || b > 0.98) continue;
                var o = eval(r, g, b);
                double yo, cbOut, crOut;
                RgbToYcc(o[0], o[1], o[2], out yo, out cbOut, out crOut);
                double chOut = Math.Sqrt(cbOut * cbOut + crOut * crOut);
                if (chOut > maxOutCh) maxOutCh = chOut;
                double w = Math.Sqrt(Math.Sqrt(cbIn * cbIn + crIn * crIn) + 0.05);
                double[] xv = { cbIn, crIn, 1.0 };
                for (int i = 0; i < 3; i++)
                {
                    for (int j = 0; j < 3; j++) A[i, j] += w * xv[i] * xv[j];
                    bb[i] += w * xv[i] * cbOut;
                    br[i] += w * xv[i] * crOut;
                }
            }

            bool isMono = maxOutCh < 0.018;
            short[] matDay, matWarm;
            sbyte[] hda, hdb, hwa, hwb;

            if (isMono)
            {
                matDay = new short[8]; matWarm = new short[8];
                hda = new sbyte[12]; hdb = new sbyte[12];
                hwa = new sbyte[12]; hwb = new sbyte[12];
            }
            else
            {
                var kb = Solve3x3(A, bb);
                var kr = Solve3x3(A, br);
                var F = new double[,] { { kb[0], kb[1] }, { kr[0], kr[1] } };
                matDay = ComposeGf1Matrix(F, F, StdRef.MatDay);
                matWarm = ComposeGf1Matrix(F, F, StdRef.MatWarm);
                hda = (sbyte[])StdRef.HueDayA.Clone(); hdb = (sbyte[])StdRef.HueDayB.Clone();
                hwa = (sbyte[])StdRef.HueWarmA.Clone(); hwb = (sbyte[])StdRef.HueWarmB.Clone();

                for (int sec = 0; sec < 12; sec++)
                {
                    double rad = (sec * 30.0 + 15.0) * Math.PI / 180.0;
                    double sumRatio = 0, sumDh = 0; int cnt = 0;
                    foreach (double y in new[] { 0.38, 0.52, 0.66 })
                    foreach (double radSc in new[] { 0.16, 0.26 })
                    {
                        double cbIn = radSc * Math.Cos(rad), crIn = radSc * Math.Sin(rad);
                        double r = y + 1.402 * crIn, b = y + 1.772 * cbIn;
                        double g = (y - 0.299 * r - 0.114 * b) / 0.587;
                        if (r < 0.02 || r > 0.98 || g < 0.02 || g > 0.98 || b < 0.02 || b > 0.98) continue;
                        double cbP = F[0,0]*cbIn + F[0,1]*crIn, crP = F[1,0]*cbIn + F[1,1]*crIn;
                        double chP = Math.Sqrt(cbP*cbP + crP*crP);
                        if (chP < 0.02) continue;
                        var o = eval(r, g, b);
                        double yo, cbO, crO;
                        RgbToYcc(o[0], o[1], o[2], out yo, out cbO, out crO);
                        double chO = Math.Sqrt(cbO*cbO + crO*crO);
                        double dh = (Math.Atan2(crO, cbO) - Math.Atan2(crP, cbP)) * (180.0 / Math.PI);
                        while (dh > 180) dh -= 360;
                        while (dh < -180) dh += 360;
                        sumRatio += Clamp(chO / chP, 0.15, 2.2);
                        sumDh += Clamp(dh, -35, 35);
                        cnt++;
                    }
                    if (cnt > 0)
                    {
                        double avgR = sumRatio / cnt, avgDh = sumDh / cnt;
                        // Calibrated GF1 hardware: A/64 chroma scale, -B*0.55 deg CCW hue shift
                        int dAd = (int)Math.Round(((1.0 + StdRef.HueDayA[sec] / 64.0) * avgR - 1.0) * 64.0);
                        int dAw = (int)Math.Round(((1.0 + StdRef.HueWarmA[sec] / 64.0) * avgR - 1.0) * 64.0);
                        int dB = (int)Math.Round(-avgDh / 0.55);
                        hda[sec] = (sbyte)ClampInt(dAd, -64, 96);
                        hwa[sec] = (sbyte)ClampInt(dAw, -64, 96);
                        hdb[sec] = (sbyte)ClampInt(StdRef.HueDayB[sec] + dB, -64, 64);
                        hwb[sec] = (sbyte)ClampInt(StdRef.HueWarmB[sec] + dB, -64, 64);
                    }
                }
            }

            // RMS fit accuracy (including Tone + Matrix + 12-Sector Hue/Chroma!)
            var tmpLook = new Gf1Look
            {
                ToneWidths = (int[])StdRef.ToneWidths.Clone(), ToneDeltas = toneDeltas,
                MatDay = matDay, MatWarm = matWarm, HueDayA = hda, HueDayB = hdb, HueWarmA = hwa, HueWarmB = hwb
            };
            var testSrc = new byte[64 * 4];
            var testDst = new byte[64 * 4];
            var tgts = new double[64][];
            int idx64 = 0;
            double[] grid4 = { 0.15, 0.38, 0.62, 0.85 };
            foreach (double r in grid4)
            foreach (double g in grid4)
            foreach (double b in grid4)
            {
                tgts[idx64] = eval(r, g, b);
                testSrc[idx64 * 4 + 0] = (byte)Math.Round(b * 255.0);
                testSrc[idx64 * 4 + 1] = (byte)Math.Round(g * 255.0);
                testSrc[idx64 * 4 + 2] = (byte)Math.Round(r * 255.0);
                testSrc[idx64 * 4 + 3] = 255;
                idx64++;
            }
            RenderPreview(testSrc, testDst, 64, 1, tmpLook, 0.0, 0.0, null);
            double sqErr = 0;
            for (int i = 0; i < 64; i++)
            {
                double pr = testDst[i * 4 + 2] / 255.0, pg = testDst[i * 4 + 1] / 255.0, pb = testDst[i * 4 + 0] / 255.0;
                sqErr += (tgts[i][0]-pr)*(tgts[i][0]-pr) + (tgts[i][1]-pg)*(tgts[i][1]-pg) + (tgts[i][2]-pb)*(tgts[i][2]-pb);
            }
            double rms = Math.Sqrt(sqErr / (64.0 * 3.0));
            int match = ClampInt((int)Math.Round((1.0 - rms * 2.2) * 100.0), 10, 100);

            return new FitResult
            {
                ToneWidths = (int[])StdRef.ToneWidths.Clone(), ToneDeltas = toneDeltas,
                MatDay = matDay, MatWarm = matWarm, HueDayA = hda, HueDayB = hdb, HueWarmA = hwa, HueWarmB = hwb,
                IsMono = isMono, Rms = rms, MatchPct = match
            };
        }

        // ---- .CUBE (1D & 3D LUT) Parser ----
        public static ParsedImport ParseCubeFile(string path)
        {
            string title = Path.GetFileNameWithoutExtension(path);
            int size3D = 0, size1D = 0;
            double[] dMin = { 0, 0, 0 }, dMax = { 1, 1, 1 };
            var data = new List<double>();
            foreach (string raw in File.ReadAllLines(path))
            {
                string line = raw.Trim();
                if (line.Length == 0 || line[0] == '#') continue;
                if (line.StartsWith("TITLE", StringComparison.OrdinalIgnoreCase))
                {
                    var m = Regex.Match(line, "TITLE\\s+\"?([^\"]+)\"?", RegexOptions.IgnoreCase);
                    if (m.Success) title = m.Groups[1].Value.Trim();
                    continue;
                }
                if (line.StartsWith("LUT_3D_SIZE", StringComparison.OrdinalIgnoreCase)) { size3D = int.Parse(line.Split((char[])null, StringSplitOptions.RemoveEmptyEntries)[1]); continue; }
                if (line.StartsWith("LUT_1D_SIZE", StringComparison.OrdinalIgnoreCase)) { size1D = int.Parse(line.Split((char[])null, StringSplitOptions.RemoveEmptyEntries)[1]); continue; }
                if (line.StartsWith("DOMAIN_MIN", StringComparison.OrdinalIgnoreCase))
                {
                    var p = line.Split((char[])null, StringSplitOptions.RemoveEmptyEntries);
                    for (int i = 0; i < 3 && i + 1 < p.Length; i++) dMin[i] = double.Parse(p[i + 1], CultureInfo.InvariantCulture);
                    continue;
                }
                if (line.StartsWith("DOMAIN_MAX", StringComparison.OrdinalIgnoreCase))
                {
                    var p = line.Split((char[])null, StringSplitOptions.RemoveEmptyEntries);
                    for (int i = 0; i < 3 && i + 1 < p.Length; i++) dMax[i] = double.Parse(p[i + 1], CultureInfo.InvariantCulture);
                    continue;
                }
                var parts = line.Split((char[])null, StringSplitOptions.RemoveEmptyEntries);
                double v0, v1, v2;
                if (parts.Length >= 3 &&
                    double.TryParse(parts[0], NumberStyles.Float, CultureInfo.InvariantCulture, out v0) &&
                    double.TryParse(parts[1], NumberStyles.Float, CultureInfo.InvariantCulture, out v1) &&
                    double.TryParse(parts[2], NumberStyles.Float, CultureInfo.InvariantCulture, out v2))
                {
                    data.Add(v0); data.Add(v1); data.Add(v2);
                }
            }

            if (size3D > 1 && data.Count >= size3D * size3D * size3D * 3)
            {
                int N = size3D;
                double[] arr = data.ToArray();
                return new ParsedImport
                {
                    Filename = Path.GetFileName(path),
                    Kind = string.Format("3D LUT ({0}x{0}x{0})", N),
                    Title = title,
                    EvalRgb = (r, g, b) =>
                    {
                        double rn = Clamp((r - dMin[0]) / Math.Max(1e-6, dMax[0] - dMin[0]), 0, 1) * (N - 1);
                        double gn = Clamp((g - dMin[1]) / Math.Max(1e-6, dMax[1] - dMin[1]), 0, 1) * (N - 1);
                        double bn = Clamp((b - dMin[2]) / Math.Max(1e-6, dMax[2] - dMin[2]), 0, 1) * (N - 1);
                        int r0 = (int)rn, r1 = Math.Min(N - 1, r0 + 1); double fr = rn - r0;
                        int g0 = (int)gn, g1 = Math.Min(N - 1, g0 + 1); double fg = gn - g0;
                        int b0 = (int)bn, b1 = Math.Min(N - 1, b0 + 1); double fb = bn - b0;
                        double[] res = new double[3];
                        for (int ch = 0; ch < 3; ch++)
                        {
                            double c000 = arr[((b0*N + g0)*N + r0)*3 + ch], c100 = arr[((b0*N + g0)*N + r1)*3 + ch];
                            double c010 = arr[((b0*N + g1)*N + r0)*3 + ch], c110 = arr[((b0*N + g1)*N + r1)*3 + ch];
                            double c001 = arr[((b1*N + g0)*N + r0)*3 + ch], c101 = arr[((b1*N + g0)*N + r1)*3 + ch];
                            double c011 = arr[((b1*N + g1)*N + r0)*3 + ch], c111 = arr[((b1*N + g1)*N + r1)*3 + ch];
                            double c00 = c000*(1-fr) + c100*fr, c10 = c010*(1-fr) + c110*fr;
                            double c01 = c001*(1-fr) + c101*fr, c11 = c011*(1-fr) + c111*fr;
                            res[ch] = Clamp((c00*(1-fg) + c10*fg)*(1-fb) + (c01*(1-fg) + c11*fg)*fb, 0, 1);
                        }
                        return res;
                    }
                };
            }
            if (size1D > 1 && data.Count >= size1D * 3)
            {
                int N = size1D;
                double[] arr = data.ToArray();
                return new ParsedImport
                {
                    Filename = Path.GetFileName(path),
                    Kind = string.Format("1D LUT ({0} pts)", N),
                    Title = title,
                    EvalRgb = (r, g, b) =>
                    {
                        double[] vals = { r, g, b }, res = new double[3];
                        for (int ch = 0; ch < 3; ch++)
                        {
                            double vn = Clamp((vals[ch] - dMin[ch]) / Math.Max(1e-6, dMax[ch] - dMin[ch]), 0, 1) * (N - 1);
                            int i0 = (int)vn, i1 = Math.Min(N - 1, i0 + 1); double f = vn - i0;
                            res[ch] = Clamp(arr[i0*3 + ch]*(1-f) + arr[i1*3 + ch]*f, 0, 1);
                        }
                        return res;
                    }
                };
            }
            throw new Exception("Unsupported or incomplete .cube LUT file");
        }

        // ---- .XMP (Lightroom / Camera Raw) Parser ----
        public static ParsedImport ParseXmpFile(string path)
        {
            string xml = File.ReadAllText(path, Encoding.UTF8);
            Func<string, double, double> numAttr = (name, def) =>
            {
                var m = Regex.Match(xml, "crs:" + name + "=\"([^\"]+)\"", RegexOptions.IgnoreCase);
                double v;
                return (m.Success && double.TryParse(m.Groups[1].Value, NumberStyles.Float, CultureInfo.InvariantCulture, out v)) ? v : def;
            };
            Func<string, string, string> strAttr = (name, def) =>
            {
                var m = Regex.Match(xml, "crs:" + name + "=\"([^\"]+)\"", RegexOptions.IgnoreCase);
                return m.Success ? m.Groups[1].Value : def;
            };
            Func<string, Tuple<double[], double[]>> parseCurve = tag =>
            {
                var m = Regex.Match(xml, "<crs:" + tag + ">([\\s\\S]*?)</crs:" + tag + ">", RegexOptions.IgnoreCase);
                if (!m.Success) return null;
                var xs = new List<double>(); var ys = new List<double>();
                foreach (Match mm in Regex.Matches(m.Groups[1].Value, "<rdf:li>\\s*([0-9.\\-]+)\\s*,\\s*([0-9.\\-]+)\\s*</rdf:li>"))
                {
                    xs.Add(double.Parse(mm.Groups[1].Value, CultureInfo.InvariantCulture) / 255.0);
                    ys.Add(double.Parse(mm.Groups[2].Value, CultureInfo.InvariantCulture) / 255.0);
                }
                return xs.Count >= 2 ? Tuple.Create(xs.ToArray(), ys.ToArray()) : null;
            };

            var nm = Regex.Match(xml, "<crs:Name>[\\s\\S]*?<rdf:li[^>]*>([^<]+)</rdf:li>", RegexOptions.IgnoreCase);
            string title = nm.Success ? nm.Groups[1].Value.Trim() : Path.GetFileNameWithoutExtension(path);

            double exp = numAttr("Exposure2012", 0), con = numAttr("Contrast2012", 0);
            double hi = numAttr("Highlights2012", 0), sh = numAttr("Shadows2012", 0);
            double wht = numAttr("Whites2012", 0), blk = numAttr("Blacks2012", 0);
            double sat = numAttr("Saturation", 0), vib = numAttr("Vibrance", 0);
            double incTemp = numAttr("IncrementalTemperature", 0), incTint = numAttr("IncrementalTint", 0);
            bool mono = strAttr("ConvertToGrayscale", "False").Equals("true", StringComparison.OrdinalIgnoreCase);
            var cL = parseCurve("ToneCurvePV2012");
            var cR = parseCurve("ToneCurvePV2012Red");
            var cG = parseCurve("ToneCurvePV2012Green");
            var cB = parseCurve("ToneCurvePV2012Blue");
            double spShH = numAttr("SplitToningShadowHue", numAttr("ColorGradeShadowHue", 0));
            double spShS = numAttr("SplitToningShadowSaturation", numAttr("ColorGradeShadowSat", 0));
            double spHiH = numAttr("SplitToningHighlightHue", numAttr("ColorGradeHighlightHue", 0));
            double spHiS = numAttr("SplitToningHighlightSaturation", numAttr("ColorGradeHighlightSat", 0));
            double cRH = numAttr("RedHue", 0), cRS = numAttr("RedSaturation", 0);
            double cGH = numAttr("GreenHue", 0), cGS = numAttr("GreenSaturation", 0);
            double cBH = numAttr("BlueHue", 0), cBS = numAttr("BlueSaturation", 0);

            string[] hNames = { "Red", "Orange", "Yellow", "Green", "Aqua", "Blue", "Purple", "Magenta" };
            double[] hDegs  = { 90, 120, 155, 210, 265, 335, 25, 60 };
            double[] hH = new double[8], hS = new double[8], hL = new double[8];
            for (int i = 0; i < 8; i++)
            {
                hH[i] = numAttr("HueAdjustment" + hNames[i], 0);
                hS[i] = numAttr("SaturationAdjustment" + hNames[i], 0);
                hL[i] = numAttr("LuminanceAdjustment" + hNames[i], 0);
            }

            Func<Tuple<double[], double[]>, double, double> evalC = (cv, v) =>
                cv == null ? v : Clamp(Interp1(v, cv.Item1, cv.Item2), 0, 1);

            double evGain = Math.Pow(2.0, exp * 0.45);
            double conP = 1.0 + con / 130.0;
            double shN = sh / 100.0, hiN = hi / 100.0;
            double blkN = blk / 450.0, whtN = 1.0 + wht / 450.0;

            Func<double, double> shapeCh = v =>
            {
                double x = Clamp(v * evGain, 0, 1);
                if (Math.Abs(conP - 1.0) > 1e-3)
                    x = x < 0.48 ? 0.48 * Math.Pow(Math.Max(x, 1e-6) / 0.48, conP) : 1.0 - 0.52 * Math.Pow(Math.Max(1.0 - x, 0.0) / 0.52, conP);
                if (shN != 0 && x < 0.4) x = 0.4 * Math.Pow(Math.Max(x, 1e-6) / 0.4, Math.Pow(2.0, -shN * 0.6));
                if (hiN != 0 && x > 0.55) { double t = (x - 0.55) / 0.45; x = 0.55 + 0.45 * (t + hiN * 0.35 * t * (1.0 - t)); }
                return evalC(cL, Clamp(blkN + (whtN - blkN) * x, 0, 1));
            };

            return new ParsedImport
            {
                Filename = Path.GetFileName(path),
                Kind = "Lightroom / ACR XMP",
                Title = title,
                EvalRgb = (r0, g0, b0) =>
                {
                    double r = Clamp(evalC(cR, shapeCh(r0)) * (1.0 + incTemp * 0.0022 + incTint * 0.0012), 0, 1);
                    double g = Clamp(evalC(cG, shapeCh(g0)) * (1.0 - incTint * 0.0020), 0, 1);
                    double b = Clamp(evalC(cB, shapeCh(b0)) * (1.0 - incTemp * 0.0024 + incTint * 0.0012), 0, 1);
                    double y, cb, cr; RgbToYcc(r, g, b, out y, out cb, out cr);
                    if (mono) return new[] { y, y, y };

                    double ang = Math.Atan2(cr, cb) * (180.0 / Math.PI);
                    if (ang < 0) ang += 360.0;
                    double ch = Math.Sqrt(cb*cb + cr*cr);
                    double satK = 1.0 + sat / 100.0 + (vib / 160.0) * (1.0 - Math.Min(ch * 2.2, 0.8));
                    double dh = 0, ds = satK, dl = 0;
                    for (int i = 0; i < 8; i++)
                    {
                        if (hH[i] == 0 && hS[i] == 0 && hL[i] == 0) continue;
                        double diff = (ang - hDegs[i] + 540.0) % 360.0 - 180.0;
                        double w = Math.Exp(-((diff / 34.0) * (diff / 34.0)));
                        dh += w * hH[i] * 0.25; ds *= 1.0 + w * (hS[i] / 130.0); dl += w * (hL[i] / 400.0);
                    }
                    if (cRH != 0 || cGH != 0 || cBH != 0 || cRS != 0 || cGS != 0 || cBS != 0)
                    {
                        double wR = Math.Exp(-Math.Pow(((ang - 90 + 540) % 360 - 180) / 55.0, 2));
                        double wG = Math.Exp(-Math.Pow(((ang - 210 + 540) % 360 - 180) / 55.0, 2));
                        double wB = Math.Exp(-Math.Pow(((ang - 335 + 540) % 360 - 180) / 55.0, 2));
                        dh += wR * cRH * 0.18 + wG * cGH * 0.18 + wB * cBH * 0.18;
                        ds *= 1.0 + (wR * cRS + wG * cGS + wB * cBS) / 200.0;
                    }
                    double rad2 = (ang + dh) * Math.PI / 180.0;
                    ch = Clamp(ch * ds, 0, 0.65);
                    cb = ch * Math.Cos(rad2); cr = ch * Math.Sin(rad2);
                    y = Clamp(y + dl, 0, 1);
                    if (spShS > 0 || spHiS > 0)
                    {
                        double ws = (1 - y) * (1 - y) * (spShS / 100.0) * 0.08;
                        double wh = y * y * (spHiS / 100.0) * 0.08;
                        cb += ws * Math.Cos(spShH * Math.PI / 180.0) + wh * Math.Cos(spHiH * Math.PI / 180.0);
                        cr += ws * Math.Sin(spShH * Math.PI / 180.0) + wh * Math.Sin(spHiH * Math.PI / 180.0);
                    }
                    double ro = Clamp(y + 1.402 * cr, 0, 1), bo = Clamp(y + 1.772 * cb, 0, 1);
                    double go = Clamp((y - 0.299 * ro - 0.114 * bo) / 0.587, 0, 1);
                    return new[] { ro, go, bo };
                }
            };
        }

        // ---- Canister Palette Matching src/hook/osd.c ----
        public static void GetCanisterColors(Gf1Look s, out Color body, out Color band, out Color fg)
        {
            Func<int, Color> rgb = v => Color.FromArgb((v >> 16) & 0xFF, (v >> 8) & 0xFF, v & 0xFF);
            bool bw = IsMono(s);
            char b0 = s.Brand.Length > 0 ? s.Brand[0] : '\0';
            char b1 = s.Brand.Length > 1 ? s.Brand[1] : '\0';
            char n0 = s.Name.Length > 0 ? s.Name[0] : '\0';
            char n1 = s.Name.Length > 1 ? s.Name[1] : '\0';
            if (bw)
            {
                if (b0 == 'I') { body = rgb(0xC8CDD6); band = rgb(0x181A1F); fg = rgb(0x111111); return; }
                body = rgb(0x2C303A); fg = Color.White;
                band = b0 == 'K' ? rgb(0xE5A93C) : (b0 == 'F' && b1 == 'u') ? rgb(0x2F9E66) : b0 == 'A' ? rgb(0xD94343) : rgb(0xE6EAF2);
                return;
            }
            if (b0 == 'K')
            {
                if (n0 == 'P') { body = rgb(0xE8B47C); band = rgb(0xE06D2B); fg = rgb(0x111111); return; }
                if (n0 == 'K' || (n0 == 'E' && n1 == 'k' && s.Name.Length > 4 && s.Name[4] == 'r')) { body = rgb(0xE06D2B); band = rgb(0xE5A93C); fg = Color.White; return; }
                if (n0 == 'V') { body = rgb(0x4B5A73); band = rgb(0xE5A93C); fg = Color.White; return; }
                if (s.CanisterPal[1] == 7) { body = rgb(0xEFE2C0); band = rgb(0x2BB5CC); fg = rgb(0x111111); return; }
                body = rgb(0xE5A93C); band = rgb(0xD94343); fg = rgb(0x111111); return;
            }
            if (b0 == 'F' && b1 == 'u')
            {
                if (n0 == 'V') { body = rgb(0x27995E); band = rgb(0x8B4EC7); fg = Color.White; return; }
                if (n0 == 'E' || (n0 == 'C' && s.Name.Length > 8 && s.Name[8] == 'C')) { body = rgb(0x1D7D82); band = rgb(0xEEF2F7); fg = Color.White; return; }
                if ((n0 == 'P' && s.Name.Length > 3 && s.Name[3] == 'v') || n0 == 'A' || (n0 == 'S' && n1 == 'e')) { body = rgb(0x27995E); band = rgb(0x2BB5CC); fg = Color.White; return; }
                body = rgb(0x62CC94); band = rgb(0xEEF2F7); fg = rgb(0x111111); return;
            }
            if (b0 == 'A') { body = rgb(0xD94343); band = rgb(0xE5A93C); fg = Color.White; return; }
            if (b0 == 'C') { if (n0 == '8') { body = rgb(0x2B5DB8); band = rgb(0xE63946); fg = Color.White; } else { body = rgb(0x2BB5CC); band = rgb(0xE5A93C); fg = rgb(0x111111); } return; }
            if (b0 == 'L') { body = rgb(0x8B4EC7); band = rgb(0xE5A93C); fg = Color.White; return; }
            body = rgb(0x4B5A73); band = rgb(0x2BB5CC); fg = Color.White;
        }

        // ---- Built-in High-Quality Photographic Calibration Chart (GDI+) ----
        public static Bitmap GenerateSamplePhoto(int W = 900, int H = 600)
        {
            var bmp = new Bitmap(W, H, PixelFormat.Format32bppArgb);
            using (var g = Graphics.FromImage(bmp))
            {
                g.SmoothingMode = System.Drawing.Drawing2D.SmoothingMode.AntiAlias;
                // Sunset sky gradient
                using (var br = new System.Drawing.Drawing2D.LinearGradientBrush(new Rectangle(0, 0, W, 330), Color.FromArgb(29, 78, 137), Color.FromArgb(242, 157, 99), 90f))
                {
                    var cb = new System.Drawing.Drawing2D.ColorBlend(4)
                    {
                        Colors = new[] { Color.FromArgb(29, 78, 137), Color.FromArgb(87, 152, 201), Color.FromArgb(230, 195, 156), Color.FromArgb(242, 157, 99) },
                        Positions = new[] { 0f, 0.42f, 0.78f, 1f }
                    };
                    br.InterpolationColors = cb;
                    g.FillRectangle(br, 0, 0, W, 330);
                }
                // Mountains & green hills
                using (var br = new SolidBrush(Color.FromArgb(60, 90, 109)))
                    g.FillPolygon(br, new[] { new Point(0,325), new Point(170,215), new Point(350,290), new Point(560,195), new Point(750,275), new Point(900,225), new Point(900,360), new Point(0,360) });
                using (var br = new System.Drawing.Drawing2D.LinearGradientBrush(new Rectangle(0, 270, W, 140), Color.FromArgb(59, 122, 72), Color.FromArgb(27, 54, 36), 90f))
                    g.FillPolygon(br, new[] { new Point(0,335), new Point(220,285), new Point(470,325), new Point(700,350), new Point(900,300), new Point(900,400), new Point(0,400) });

                // Warm sun glow
                using (var path = new System.Drawing.Drawing2D.GraphicsPath())
                {
                    path.AddEllipse(560, -10, 260, 260);
                    using (var pgb = new System.Drawing.Drawing2D.PathGradientBrush(path))
                    {
                        pgb.CenterColor = Color.FromArgb(250, 255, 248, 225);
                        pgb.SurroundColors = new[] { Color.FromArgb(0, 255, 190, 110) };
                        g.FillEllipse(pgb, 560, -10, 260, 260);
                    }
                }

                // 3 Portrait Skin-Tone Spheres
                int[,] sk = {
                    { 135, 155, 0xFFE1CB, 0xDFA483, 0x8A523C },
                    { 270, 155, 0xF1BE96, 0xB97A54, 0x623721 },
                    { 405, 155, 0xC48460, 0x7C472D, 0x381C11 },
                };
                for (int i = 0; i < 3; i++)
                {
                    int cx = sk[i, 0], cy = sk[i, 1], r = 56;
                    using (var path = new System.Drawing.Drawing2D.GraphicsPath())
                    {
                        path.AddEllipse(cx - r, cy - r, r * 2, r * 2);
                        using (var pgb = new System.Drawing.Drawing2D.PathGradientBrush(path))
                        {
                            pgb.CenterPoint = new PointF(cx - 18, cy - 18);
                            pgb.CenterColor = Color.FromArgb(255, Color.FromArgb(sk[i, 2]));
                            pgb.SurroundColors = new[] { Color.FromArgb(255, Color.FromArgb(sk[i, 4])) };
                            g.FillEllipse(pgb, cx - r, cy - r, r * 2, r * 2);
                        }
                    }
                }

                // Bottom calibration board (ColorChecker 24 + Hue spectrum + Grayscale)
                using (var br = new SolidBrush(Color.FromArgb(25, 28, 34))) g.FillRectangle(br, 0, 392, W, H - 392);
                int[] patches = {
                    0x735244,0xC29682,0x627A9D,0x576C43,0x8580B1,0x67BDAA,
                    0xD67E2C,0x505BA6,0xC15A63,0x5E3C6C,0x9DBC40,0xE0A32E,
                    0x383D96,0x469449,0xAF363C,0xE7C71F,0xBB5695,0x0885A1,
                    0xF3F3F2,0xC8C8C8,0xA0A0A0,0x7A7A79,0x555555,0x343434,
                };
                for (int i = 0; i < 24; i++)
                {
                    int col = i % 6, row = i / 6;
                    using (var br = new SolidBrush(Color.FromArgb(255, Color.FromArgb(patches[i]))))
                        g.FillRectangle(br, 28 + col * 68, 408 + row * 42, 62, 36);
                }
                // Hue bar
                for (int x = 0; x < 416; x++)
                {
                    double h = (x / 416.0) * 360.0;
                    using (var p = new Pen(HslToColor(h, 0.82, 0.52)))
                        g.DrawLine(p, 456 + x, 408, 456 + x, 464);
                }
                // Smooth gray ramp
                using (var br = new System.Drawing.Drawing2D.LinearGradientBrush(new Rectangle(456, 476, 416, 44), Color.FromArgb(8,8,8), Color.FromArgb(250,250,250), 0f))
                    g.FillRectangle(br, 456, 476, 416, 44);
                // 11-zone step wedge
                for (int z = 0; z < 11; z++)
                {
                    int v = (int)Math.Round(z * 25.5);
                    using (var br = new SolidBrush(Color.FromArgb(v, v, v)))
                        g.FillRectangle(br, 456 + z * 38, 530, 36, 40);
                }
            }
            return bmp;
        }

        private static Color HslToColor(double h, double s, double l)
        {
            double c = (1 - Math.Abs(2 * l - 1)) * s;
            double x = c * (1 - Math.Abs((h / 60.0) % 2 - 1));
            double m = l - c / 2;
            double r = 0, g = 0, b = 0;
            if (h < 60) { r = c; g = x; }
            else if (h < 120) { r = x; g = c; }
            else if (h < 180) { g = c; b = x; }
            else if (h < 240) { g = x; b = c; }
            else if (h < 300) { r = x; b = c; }
            else { r = c; b = x; }
            return Color.FromArgb(ClampInt((int)((r+m)*255),0,255), ClampInt((int)((g+m)*255),0,255), ClampInt((int)((b+m)*255),0,255));
        }

        public static byte[] BitmapToBgra(Bitmap bmp)
        {
            var rect = new Rectangle(0, 0, bmp.Width, bmp.Height);
            var bd = bmp.LockBits(rect, ImageLockMode.ReadOnly, PixelFormat.Format32bppArgb);
            try
            {
                byte[] buf = new byte[bmp.Width * bmp.Height * 4];
                if (bd.Stride == bmp.Width * 4)
                    Marshal.Copy(bd.Scan0, buf, 0, buf.Length);
                else
                    for (int y = 0; y < bmp.Height; y++)
                        Marshal.Copy(IntPtr.Add(bd.Scan0, y * bd.Stride), buf, y * bmp.Width * 4, bmp.Width * 4);
                return buf;
            }
            finally { bmp.UnlockBits(bd); }
        }

        public static void BgraToBitmap(byte[] bgra, Bitmap bmp)
        {
            var rect = new Rectangle(0, 0, bmp.Width, bmp.Height);
            var bd = bmp.LockBits(rect, ImageLockMode.WriteOnly, PixelFormat.Format32bppArgb);
            try
            {
                if (bd.Stride == bmp.Width * 4)
                    Marshal.Copy(bgra, 0, bd.Scan0, bgra.Length);
                else
                    for (int y = 0; y < bmp.Height; y++)
                        Marshal.Copy(bgra, y * bmp.Width * 4, IntPtr.Add(bd.Scan0, y * bd.Stride), bmp.Width * 4);
            }
            finally { bmp.UnlockBits(bd); }
        }
    }
}
