/*
 * StudioControls.cs - Custom Double-Buffered Darkroom WinForms Controls for GF1 Film Studio.
 * Zero browser / zero WebView: 100% native GDI+ rendering.
 */
using System;
using System.Drawing;
using System.Drawing.Drawing2D;
using System.Runtime.InteropServices;
using System.Windows.Forms;

namespace GF1FilmStudio
{
    public static class Theme
    {
        public static readonly Color Bg        = Color.FromArgb(15, 17, 21);
        public static readonly Color Panel     = Color.FromArgb(22, 25, 32);
        public static readonly Color Panel2    = Color.FromArgb(29, 33, 43);
        public static readonly Color Border    = Color.FromArgb(44, 50, 64);
        public static readonly Color BorderHi  = Color.FromArgb(68, 78, 98);
        public static readonly Color Text      = Color.FromArgb(234, 238, 246);
        public static readonly Color Muted     = Color.FromArgb(142, 152, 172);
        public static readonly Color Accent    = Color.FromArgb(229, 169, 60);
        public static readonly Color AccentDim = Color.FromArgb(56, 46, 26);
        public static readonly Color Green     = Color.FromArgb(69, 196, 134);
        public static readonly Color Cyan      = Color.FromArgb(56, 189, 248);

        [DllImport("dwmapi.dll")]
        private static extern int DwmSetWindowAttribute(IntPtr hwnd, int attr, ref int attrValue, int attrSize);

        public static void EnableDarkTitleBar(IntPtr hwnd)
        {
            try
            {
                int v = 1;
                DwmSetWindowAttribute(hwnd, 20, ref v, sizeof(int));
                DwmSetWindowAttribute(hwnd, 19, ref v, sizeof(int));
            }
            catch { }
        }

        public static Button MakeBtn(string text, bool accent = false, int width = 0)
        {
            var b = new Button
            {
                Text = text,
                FlatStyle = FlatStyle.Flat,
                Height = 28,
                AutoSize = width <= 0,
                Padding = new Padding(8, 0, 8, 0),
                Font = new Font("Segoe UI", 8.5f, FontStyle.Bold),
                BackColor = accent ? Accent : Panel2,
                ForeColor = accent ? Color.FromArgb(18, 20, 24) : Text,
                Cursor = Cursors.Hand,
                TabStop = false,
            };
            if (width > 0) b.Width = width;
            b.FlatAppearance.BorderColor = accent ? Color.FromArgb(245, 196, 98) : BorderHi;
            b.FlatAppearance.MouseOverBackColor = accent ? Color.FromArgb(242, 186, 82) : Color.FromArgb(40, 46, 60);
            b.FlatAppearance.MouseDownBackColor = accent ? Color.FromArgb(204, 146, 44) : Color.FromArgb(24, 28, 36);
            return b;
        }
    }

    // Precision Custom-Painted Dark Slider with Label & Live Readout
    public class StudioSlider : Control
    {
        public string LabelText { get; set; }
        public double Min { get; set; }
        public double Max { get; set; }
        public double Step { get; set; }
        public string FormatStr { get; set; }
        public double DefaultVal { get; set; }
        public event EventHandler ValueChanged;
        public event EventHandler DragStarted;

        private double _val;
        private bool _dragging;
        private Rectangle _trackRect;

        public double Value
        {
            get { return _val; }
            set { SetValue(value, false); }
        }

        public StudioSlider(string label, double min, double max, double def, double step, string fmt = "0.00")
        {
            LabelText = label; Min = min; Max = max; DefaultVal = def; _val = def; Step = step; FormatStr = fmt;
            DoubleBuffered = true;
            Height = 24;
            Cursor = Cursors.Hand;
            Font = new Font("Segoe UI", 8.5f);
        }

        public void SetValue(double v, bool fireEvent)
        {
            v = Gf1Engine.Clamp(v, Min, Max);
            if (Step > 0) v = Math.Round(v / Step) * Step;
            v = Gf1Engine.Clamp(v, Min, Max);
            if (Math.Abs(v - _val) > 1e-7)
            {
                _val = v;
                Invalidate();
                if (fireEvent && ValueChanged != null) ValueChanged(this, EventArgs.Empty);
            }
            else Invalidate();
        }

        protected override void OnPaint(PaintEventArgs e)
        {
            var g = e.Graphics;
            g.SmoothingMode = SmoothingMode.AntiAlias;
            g.Clear(Parent != null ? Parent.BackColor : Theme.Panel2);

            int lblW = 104, valW = 48;
            int tx = lblW + 6, tw = Math.Max(40, Width - lblW - valW - 14);
            int ty = Height / 2;
            _trackRect = new Rectangle(tx, 0, tw, Height);

            TextRenderer.DrawText(g, LabelText, Font, new Rectangle(0, 0, lblW, Height),
                Enabled ? Color.FromArgb(208, 214, 228) : Theme.Muted,
                TextFormatFlags.VerticalCenter | TextFormatFlags.Left | TextFormatFlags.EndEllipsis);

            // Track background
            using (var br = new SolidBrush(Color.FromArgb(46, 54, 70)))
                g.FillRectangle(br, tx, ty - 2, tw, 4);

            double frac = (Max > Min) ? (_val - Min) / (Max - Min) : 0;
            double defFrac = (Max > Min) ? (DefaultVal - Min) / (Max - Min) : 0;
            int thumbX = tx + (int)Math.Round(frac * tw);
            int defX = tx + (int)Math.Round(defFrac * tw);

            // Active fill from default tick to thumb
            int x0 = Math.Min(defX, thumbX), x1 = Math.Max(defX, thumbX);
            using (var br = new SolidBrush(Enabled ? Theme.Accent : Theme.Muted))
                g.FillRectangle(br, x0, ty - 2, Math.Max(2, x1 - x0), 4);

            // Thumb
            using (var br = new SolidBrush(Enabled ? Theme.Accent : Theme.Muted))
            using (var pen = new Pen(Theme.Panel, 2))
            {
                g.FillEllipse(br, thumbX - 6, ty - 6, 12, 12);
                g.DrawEllipse(pen, thumbX - 6, ty - 6, 12, 12);
            }

            string vTxt = _val.ToString(FormatStr);
            TextRenderer.DrawText(g, vTxt, new Font("Consolas", 8.5f),
                new Rectangle(Width - valW, 0, valW, Height),
                Enabled ? Theme.Accent : Theme.Muted,
                TextFormatFlags.VerticalCenter | TextFormatFlags.Right);
        }

        private void UpdateFromMouse(int mx)
        {
            if (_trackRect.Width <= 0) return;
            double f = Gf1Engine.Clamp((double)(mx - _trackRect.X) / _trackRect.Width, 0.0, 1.0);
            SetValue(Min + f * (Max - Min), true);
        }

        protected override void OnMouseDown(MouseEventArgs e)
        {
            base.OnMouseDown(e);
            if (!Enabled) return;
            if (e.Button == MouseButtons.Right)
            {
                if (DragStarted != null) DragStarted(this, EventArgs.Empty);
                SetValue(DefaultVal, true);
                return;
            }
            if (e.Button == MouseButtons.Left)
            {
                _dragging = true;
                if (DragStarted != null) DragStarted(this, EventArgs.Empty);
                UpdateFromMouse(e.X);
            }
        }

        protected override void OnMouseMove(MouseEventArgs e)
        {
            base.OnMouseMove(e);
            if (_dragging && Enabled) UpdateFromMouse(e.X);
        }

        protected override void OnMouseUp(MouseEventArgs e)
        {
            base.OnMouseUp(e);
            _dragging = false;
        }

        protected override void OnDoubleClick(EventArgs e)
        {
            base.OnDoubleClick(e);
            if (!Enabled) return;
            if (DragStarted != null) DragStarted(this, EventArgs.Empty);
            SetValue(DefaultVal, true);
        }
    }

    // Interactive 28-segment GF1 Tone Curve with 7 Draggable Control Knots
    public class ToneCurveControl : Control
    {
        public double[] ToneLut256 { get; set; }
        public double[] Knots = new double[7];
        public event Action<int, double> KnotDragged;
        public event EventHandler DragStarted;

        private int _dragIdx = -1;
        private const int Pad = 16;

        public ToneCurveControl()
        {
            DoubleBuffered = true;
            BackColor = Color.FromArgb(13, 16, 22);
            Cursor = Cursors.Cross;
        }

        protected override void OnPaint(PaintEventArgs e)
        {
            var g = e.Graphics;
            g.SmoothingMode = SmoothingMode.AntiAlias;
            g.Clear(BackColor);

            int w = Width - 2 * Pad, h = Height - 2 * Pad;
            using (var pen = new Pen(Color.FromArgb(34, 41, 56), 1))
            {
                for (int i = 0; i <= 4; i++)
                {
                    int gx = Pad + (int)(w * i / 4.0);
                    int gy = Pad + (int)(h * i / 4.0);
                    g.DrawLine(pen, gx, Pad, gx, Pad + h);
                    g.DrawLine(pen, Pad, gy, Pad + w, gy);
                }
            }
            using (var dash = new Pen(Color.FromArgb(110, 140, 150, 170), 1) { DashStyle = DashStyle.Dash })
                g.DrawLine(dash, Pad, Pad + h, Pad + w, Pad);

            if (ToneLut256 != null && ToneLut256.Length == 256)
            {
                var pts = new PointF[256];
                for (int i = 0; i < 256; i++)
                {
                    pts[i] = new PointF(Pad + (float)(i / 255.0 * w), Pad + h - (float)(ToneLut256[i] * h));
                }
                using (var pen = new Pen(Theme.Accent, 2.2f))
                    g.DrawLines(pen, pts);

                for (int k = 0; k < Knots.Length; k++)
                {
                    double t = (double)k / (Knots.Length - 1);
                    int idx = (int)Math.Round(t * 255);
                    float kx = Pad + (float)(t * w);
                    float ky = Pad + h - (float)(ToneLut256[idx] * h);
                    float r = k == _dragIdx ? 6f : 4.5f;
                    using (var br = new SolidBrush(k == _dragIdx ? Color.White : Theme.Accent))
                    using (var pen = new Pen(Color.Black, 1.5f))
                    {
                        g.FillEllipse(br, kx - r, ky - r, r * 2, r * 2);
                        g.DrawEllipse(pen, kx - r, ky - r, r * 2, r * 2);
                    }
                }
            }
            using (var pen = new Pen(Theme.Border, 1))
                g.DrawRectangle(pen, 0, 0, Width - 1, Height - 1);
        }

        protected override void OnMouseDown(MouseEventArgs e)
        {
            base.OnMouseDown(e);
            if (e.Button != MouseButtons.Left) return;
            double nx = Gf1Engine.Clamp((double)(e.X - Pad) / Math.Max(1, Width - 2 * Pad), 0, 1);
            int best = -1; double bestD = 0.09;
            for (int k = 0; k < Knots.Length; k++)
            {
                double d = Math.Abs(nx - (double)k / (Knots.Length - 1));
                if (d < bestD) { bestD = d; best = k; }
            }
            if (best >= 0)
            {
                _dragIdx = best;
                if (DragStarted != null) DragStarted(this, EventArgs.Empty);
                Invalidate();
            }
        }

        protected override void OnMouseMove(MouseEventArgs e)
        {
            base.OnMouseMove(e);
            if (_dragIdx < 0) return;
            double ny = Gf1Engine.Clamp(1.0 - (double)(e.Y - Pad) / Math.Max(1, Height - 2 * Pad), 0, 1);
            if (KnotDragged != null) KnotDragged(_dragIdx, ny);
        }

        protected override void OnMouseUp(MouseEventArgs e)
        {
            base.OnMouseUp(e);
            _dragIdx = -1;
            Invalidate();
        }
    }

    // Interactive 12-Sector GF1 Hardware Colour Wheel
    public class ColorWheelControl : Control
    {
        public sbyte[] ArrA { get; set; }
        public sbyte[] ArrB { get; set; }
        public sbyte[] StdA { get; set; }
        public sbyte[] StdB { get; set; }
        public int ActiveSector { get; set; }
        public event Action<int> SectorSelected;

        private PointF[] _nodes = new PointF[12];

        public ColorWheelControl()
        {
            DoubleBuffered = true;
            BackColor = Color.FromArgb(13, 16, 22);
            Cursor = Cursors.Hand;
        }

        protected override void OnPaint(PaintEventArgs e)
        {
            var g = e.Graphics;
            g.SmoothingMode = SmoothingMode.AntiAlias;
            g.Clear(BackColor);

            float cx = Width / 2f, cy = Height / 2f, R = Math.Min(Width, Height) * 0.40f;
            using (var pen = new Pen(Color.FromArgb(37, 44, 59), 1))
            {
                foreach (float f in new[] { 0.45f, 0.72f, 1.0f })
                    g.DrawEllipse(pen, cx - R * f, cy - R * f, R * 2 * f, R * 2 * f);
            }

            // Standard reference dodecagon
            var refPts = new PointF[12];
            for (int k = 0; k < 12; k++)
            {
                double ang = (k * 30.0 - 90.0) * Math.PI / 180.0;
                refPts[k] = new PointF(cx + (float)(R * 0.68 * Math.Cos(ang)), cy + (float)(R * 0.68 * Math.Sin(ang)));
            }
            using (var dash = new Pen(Color.FromArgb(100, 140, 150, 170), 1) { DashStyle = DashStyle.Dash })
                g.DrawPolygon(dash, refPts);

            if (ArrA != null && ArrB != null && StdA != null && StdB != null)
            {
                for (int k = 0; k < 12; k++)
                {
                    double ratio = Gf1Engine.Clamp((1.0 + ArrA[k] / 64.0) / Math.Max(0.15, 1.0 + StdA[k] / 64.0), 0.12, 1.50);
                    double dh = -(ArrB[k] - StdB[k]) * 0.55;
                    double ang = (k * 30.0 + 15.0 - 90.0 + dh) * Math.PI / 180.0;
                    double rr = R * 0.68 * ratio;
                    _nodes[k] = new PointF(cx + (float)(rr * Math.Cos(ang)), cy + (float)(rr * Math.Sin(ang)));
                }
                using (var br = new SolidBrush(Color.FromArgb(46, Theme.Accent)))
                using (var pen = new Pen(Theme.Accent, 2f))
                {
                    g.FillPolygon(br, _nodes);
                    g.DrawPolygon(pen, _nodes);
                }
                for (int k = 0; k < 12; k++)
                {
                    bool act = k == ActiveSector;
                    float nr = act ? 6.5f : 4.5f;
                    using (var br = new SolidBrush(Gf1Engine.Sectors[k].Color))
                    using (var pen = new Pen(act ? Color.White : Color.Black, act ? 2.2f : 1.3f))
                    {
                        g.FillEllipse(br, _nodes[k].X - nr, _nodes[k].Y - nr, nr * 2, nr * 2);
                        g.DrawEllipse(pen, _nodes[k].X - nr, _nodes[k].Y - nr, nr * 2, nr * 2);
                    }
                }
            }
            using (var pen = new Pen(Theme.Border, 1))
                g.DrawRectangle(pen, 0, 0, Width - 1, Height - 1);
        }

        protected override void OnMouseDown(MouseEventArgs e)
        {
            base.OnMouseDown(e);
            int best = -1; double bestD = 22.0;
            for (int k = 0; k < 12; k++)
            {
                double d = Math.Sqrt(Math.Pow(e.X - _nodes[k].X, 2) + Math.Pow(e.Y - _nodes[k].Y, 2));
                if (d < bestD) { bestD = d; best = k; }
            }
            if (best >= 0 && SectorSelected != null) SectorSelected(best);
        }
    }

    // Live Photo Preview Viewport with Before/After Split Bar
    public class PreviewControl : Control
    {
        public Bitmap Image { get; set; }
        public bool ShowSplit { get; set; }
        public double SplitRatio { get; set; }
        public string RightTag { get; set; }
        public bool ShowLeftTag { get; set; }
        public bool ShowRightTag { get; set; }
        public event Action<double> SplitChanged;

        private bool _dragging;
        private Rectangle _imgRect;

        public PreviewControl()
        {
            DoubleBuffered = true;
            BackColor = Color.FromArgb(11, 13, 17);
            Cursor = Cursors.SizeWE;
            SplitRatio = 0.5;
        }

        protected override void OnPaint(PaintEventArgs e)
        {
            var g = e.Graphics;
            g.Clear(BackColor);
            if (Image == null) return;

            int pad = 12;
            int aw = Math.Max(10, Width - 2 * pad), ah = Math.Max(10, Height - 2 * pad);
            double sc = Math.Min((double)aw / Image.Width, (double)ah / Image.Height);
            int dw = Math.Max(1, (int)(Image.Width * sc));
            int dh = Math.Max(1, (int)(Image.Height * sc));
            int dx = (Width - dw) / 2, dy = (Height - dh) / 2;
            _imgRect = new Rectangle(dx, dy, dw, dh);

            g.InterpolationMode = InterpolationMode.HighQualityBicubic;
            g.DrawImage(Image, _imgRect);
            using (var pen = new Pen(Color.FromArgb(40, 255, 255, 255), 1))
                g.DrawRectangle(pen, dx, dy, dw - 1, dh - 1);

            g.SmoothingMode = SmoothingMode.AntiAlias;
            if (ShowSplit)
            {
                int sx = dx + (int)(dw * SplitRatio);
                using (var pen = new Pen(Theme.Accent, 2f))
                    g.DrawLine(pen, sx, dy, sx, dy + dh);
                int cy = dy + dh / 2;
                using (var br = new SolidBrush(Theme.Accent))
                using (var pen = new Pen(Color.White, 2f))
                {
                    g.FillEllipse(br, sx - 12, cy - 12, 24, 24);
                    g.DrawEllipse(pen, sx - 12, cy - 12, 24, 24);
                }
                TextRenderer.DrawText(g, "<>", new Font("Consolas", 7.5f, FontStyle.Bold),
                    new Rectangle(sx - 12, cy - 12, 24, 24), Color.Black,
                    TextFormatFlags.HorizontalCenter | TextFormatFlags.VerticalCenter);
            }

            var tagFont = new Font("Consolas", 8f, FontStyle.Bold);
            if (ShowLeftTag) DrawTag(g, "STOCK GF1", tagFont, dx + 10, dy + 10, Color.FromArgb(190, 200, 220));
            if (ShowRightTag && !string.IsNullOrEmpty(RightTag))
            {
                var sz = TextRenderer.MeasureText(RightTag, tagFont);
                DrawTag(g, RightTag, tagFont, dx + dw - sz.Width - 18, dy + 10, Theme.Accent);
            }
        }

        private void DrawTag(Graphics g, string text, Font font, int x, int y, Color fg)
        {
            var sz = TextRenderer.MeasureText(text, font);
            var rc = new Rectangle(x, y, sz.Width + 8, sz.Height + 4);
            using (var br = new SolidBrush(Color.FromArgb(195, 14, 16, 22)))
                g.FillRectangle(br, rc);
            using (var pen = new Pen(Color.FromArgb(50, 255, 255, 255), 1))
                g.DrawRectangle(pen, rc);
            TextRenderer.DrawText(g, text, font, rc, fg, TextFormatFlags.HorizontalCenter | TextFormatFlags.VerticalCenter);
        }

        private void UpdateSplit(int mx)
        {
            if (_imgRect.Width <= 0) return;
            double r = Gf1Engine.Clamp((double)(mx - _imgRect.X) / _imgRect.Width, 0.02, 0.98);
            if (SplitChanged != null) SplitChanged(r);
        }

        protected override void OnMouseDown(MouseEventArgs e)
        {
            base.OnMouseDown(e);
            if (e.Button == MouseButtons.Left) { _dragging = true; UpdateSplit(e.X); }
        }
        protected override void OnMouseMove(MouseEventArgs e)
        {
            base.OnMouseMove(e);
            if (_dragging) UpdateSplit(e.X);
        }
        protected override void OnMouseUp(MouseEventArgs e) { base.OnMouseUp(e); _dragging = false; }
    }

    // Live RGB Histogram
    public class HistogramControl : Control
    {
        public HistData Data { get; set; }
        public HistogramControl() { DoubleBuffered = true; BackColor = Color.FromArgb(11, 13, 17); }

        protected override void OnPaint(PaintEventArgs e)
        {
            var g = e.Graphics;
            g.Clear(BackColor);
            if (Data != null)
            {
                int mx = 1;
                for (int i = 1; i < 63; i++)
                {
                    if (Data.R[i] > mx) mx = Data.R[i];
                    if (Data.G[i] > mx) mx = Data.G[i];
                    if (Data.B[i] > mx) mx = Data.B[i];
                }
                DrawCh(g, Data.R, mx, Color.FromArgb(115, 239, 83, 80));
                DrawCh(g, Data.G, mx, Color.FromArgb(115, 69, 196, 134));
                DrawCh(g, Data.B, mx, Color.FromArgb(115, 56, 189, 248));
            }
            using (var pen = new Pen(Theme.Border, 1)) g.DrawRectangle(pen, 0, 0, Width - 1, Height - 1);
        }

        private void DrawCh(Graphics g, int[] arr, int mx, Color col)
        {
            var pts = new PointF[66];
            pts[0] = new PointF(0, Height);
            for (int i = 0; i < 64; i++)
                pts[i + 1] = new PointF((float)(i / 63.0 * Width), Height - (float)(Math.Min(1.0, (double)arr[i] / mx) * (Height - 4)));
            pts[65] = new PointF(Width, Height);
            using (var br = new SolidBrush(col)) g.FillPolygon(br, pts);
        }
    }

    // GF1 35mm Film Canister Preview
    public class CanisterPreviewControl : Control
    {
        public Gf1Look Look { get; set; }
        public bool ShowLabels { get; set; }
        public CanisterPreviewControl() { DoubleBuffered = true; BackColor = Color.FromArgb(13, 16, 22); }

        protected override void OnPaint(PaintEventArgs e)
        {
            var g = e.Graphics;
            g.Clear(BackColor);
            if (Look == null) return;
            Color body, band, fg;
            Gf1Engine.GetCanisterColors(Look, out body, out band, out fg);
            float sc = Math.Min(Width / 70f, Height / 82f);
            g.TranslateTransform((Width - 70f * sc) / 2f, (Height - 82f * sc) / 2f);
            g.ScaleTransform(sc, sc);
            int cx = 10, cy = 8, cw = 46, bh = 52, by = cy + 11;

            g.FillRectangle(Brushes.Black, cx + 14, cy, 18, 6);
            using (var br = new SolidBrush(Color.FromArgb(207, 214, 230))) g.FillRectangle(br, cx + 15, cy + 1, 16, 5);
            g.FillRectangle(Brushes.Black, cx - 1, cy + 6, 48, 5);
            using (var br = new SolidBrush(Color.FromArgb(92, 100, 117))) g.FillRectangle(br, cx, cy + 7, 46, 2);
            // Film leader
            g.FillRectangle(Brushes.Black, cx + cw, cy + 18, 6, 36);
            using (var br = new SolidBrush(Color.FromArgb(43, 48, 58))) g.FillRectangle(br, cx + cw + 1, cy + 20, 4, 32);
            using (var br = new SolidBrush(Color.FromArgb(200, 205, 214)))
                for (int s = 0; s < 4; s++) g.FillRectangle(br, cx + cw + 2, cy + 22 + s * 8, 2, 3);
            // Body
            using (var br = new SolidBrush(body)) g.FillRectangle(br, cx, by, cw, 40);
            g.FillRectangle(Brushes.Black, cx, by + 40, cw, 1);
            using (var br = new SolidBrush(band)) g.FillRectangle(br, cx, by + 41, cw, 11);
            using (var br = new SolidBrush(Color.FromArgb(90, 255, 255, 255))) g.FillRectangle(br, cx + 2, by, 2, bh);
            using (var br = new SolidBrush(Color.FromArgb(110, 0, 0, 0))) g.FillRectangle(br, cx + cw - 2, by, 2, bh);
            // Bottom cap
            g.FillRectangle(Brushes.Black, cx - 1, by + bh, 48, 5);
            using (var br = new SolidBrush(Color.FromArgb(92, 100, 117))) g.FillRectangle(br, cx, by + bh + 1, 46, 2);

            if (ShowLabels)
            {
                using (var fnt = new Font("Consolas", 7.5f, FontStyle.Bold))
                using (var br = new SolidBrush(fg))
                using (var sf = new StringFormat { Alignment = StringAlignment.Center })
                {
                    string l1 = (Look.Label1 ?? "").ToUpper(); if (l1.Length > 6) l1 = l1.Substring(0, 6);
                    string l2 = (Look.Label2 ?? "").ToUpper(); if (l2.Length > 6) l2 = l2.Substring(0, 6);
                    g.DrawString(l1, fnt, br, cx + cw / 2f, by + 8, sf);
                    g.DrawString(l2, fnt, br, cx + cw / 2f, by + 21, sf);
                }
            }
        }
    }
}
