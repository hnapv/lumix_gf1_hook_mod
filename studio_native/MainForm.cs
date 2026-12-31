/*
 * MainForm.cs - 100% Native Offline Windows Desktop App for Lumix DMC-GF1 Film Hook Mod.
 * Zero browser, zero WebView, zero HTTP server: pure compiled .NET WinForms + GDI+.
 */
using System;
using System.Collections.Generic;
using System.Drawing;
using System.Drawing.Imaging;
using System.IO;
using System.IO.Compression;
using System.Reflection;
using System.Text;
using System.Windows.Forms;

[assembly: AssemblyTitle("Lumix DMC-GF1 Film Hook Studio")]
[assembly: AssemblyDescription("Native Offline Film Simulation & GF1LOOKS.BIN Editor for Panasonic Lumix DMC-GF1")]
[assembly: AssemblyVersion("1.1.0.0")]

namespace GF1FilmStudio
{
    public class UndoEntry
    {
        public int Idx;
        public Gf1Look Slot;
        public string Label;
    }

    public class MainForm : Form
    {
        private List<Gf1Look> _slots = new List<Gf1Look>();
        private List<Gf1Look> _origSlots = new List<Gf1Look>();
        private List<int> _visibleIdx = new List<int>();
        private int _activeIdx = 0;
        private string _filter = "all";

        // Undo / Redo (up to 60 steps)
        private readonly List<UndoEntry> _undo = new List<UndoEntry>();
        private readonly List<UndoEntry> _redo = new List<UndoEntry>();
        private const int MAX_UNDO = 60;

        // Photo preview buffers
        private Bitmap _srcBmp, _dstBmp;
        private byte[] _srcBgra, _dstBgra;
        private string _compareMode = "split";
        private double _splitRatio = 0.5;
        private double _warmBlend = 0.0;
        private bool _spaceHeld = false;

        // Tone & Colour baselines for non-destructive sliders
        private string _toneBaseKind = "current";
        private Func<double, double> _toneBaseFn;
        private short[] _colBaseDay, _colBaseWarm;
        private string _matTarget = "both", _hslTarget = "both";
        private int _activeSector = 3;
        private double[] _lumaOffsets = new double[12];
        private ParsedImport _lastImport;
        private bool _suppressEvents = false;

        // Top controls
        private Button _btnUndo, _btnRedo;
        private Label _lblStatus, _lblStatusRight;

        // Left sidebar
        private TextBox _txtSearch;
        private ListBox _slotList;
        private Button[] _filterBtns;

        // Center preview
        private PreviewControl _preview;
        private HistogramControl _hist;
        private CanisterPreviewControl _hudCan;
        private Label _lblHudTitle, _lblHudSub;
        private Button[] _cmpBtns, _illumBtns;

        // Right Inspector Tabs
        private Button[] _tabBtns;
        private Panel[] _tabPanels;

        // Tone controls
        private ToneCurveControl _toneGraph;
        private Label _lblToneSum;
        private ComboBox _cmbBaseCurve;
        private StudioSlider _slExp, _slCon, _slPiv, _slBlk, _slShd, _slMid, _slHi, _slWht;

        // Colour controls
        private CheckBox _chkMono;
        private Panel _pnlBwFilter, _pnlColSliders;
        private StudioSlider _slSat, _slHue, _slWarm, _slTint, _slCrP, _slCrN, _slCbP, _slCbN, _slXrb, _slXbr;
        private NumericUpDown[] _numMatDay = new NumericUpDown[8], _numMatWarm = new NumericUpDown[8];
        private Button[] _matTgtBtns;

        // 12-HSL controls
        private ColorWheelControl _wheel;
        private Button[] _hslTgtBtns, _secChipBtns = new Button[12];
        private Label _lblSecTitle;
        private StudioSlider _slSecB, _slSecA, _slSecL;

        // Import controls
        private StudioSlider _slImpStr;
        private CheckBox _chkImpRename;
        private TextBox _txtImpReport;

        // Canister controls
        private CanisterPreviewControl _bigCan;
        private TextBox _txtBrand, _txtName, _txtL1, _txtL2;
        private ComboBox _cmbCanStyle, _cmbCopyFrom;

        public MainForm()
        {
            Text = "Lumix DMC-GF1 Film Hook Studio (Native Offline)";
            Size = new Size(1400, 880);
            MinimumSize = new Size(1120, 700);
            StartPosition = FormStartPosition.CenterScreen;
            BackColor = Theme.Bg;
            ForeColor = Theme.Text;
            Font = new Font("Segoe UI", 9f);
            KeyPreview = true;
            AllowDrop = true;
            Icon = Icon.ExtractAssociatedIcon(Application.ExecutablePath);

            LoadEmbeddedData();
            BuildLayout();
            LoadSamplePhoto();
            SelectSlot(0);
            UpdateUndoButtons();
        }

        protected override void OnHandleCreated(EventArgs e)
        {
            base.OnHandleCreated(e);
            Theme.EnableDarkTitleBar(Handle);
        }

        private static byte[] LoadEmbeddedGz(string resName)
        {
            var asm = Assembly.GetExecutingAssembly();
            using (var s = asm.GetManifestResourceStream(resName))
            {
                if (s == null) return null;
                using (var gz = new GZipStream(s, CompressionMode.Decompress))
                using (var ms = new MemoryStream()) { gz.CopyTo(ms); return ms.ToArray(); }
            }
        }

        private void LoadEmbeddedData()
        {
            var refBytes = LoadEmbeddedGz("gf1_ref.json.gz");
            if (refBytes != null) Gf1Engine.LoadStdRefJson(Encoding.UTF8.GetString(refBytes));

            byte[] looksBytes = null;
            string sidecar = Path.Combine(AppDomain.CurrentDomain.BaseDirectory, "GF1LOOKS.BIN");
            if (File.Exists(sidecar)) { try { looksBytes = File.ReadAllBytes(sidecar); } catch { } }
            if (looksBytes == null) looksBytes = LoadEmbeddedGz("default_looks.bin.gz");

            if (looksBytes != null)
            {
                try { _slots = Gf1Engine.ParseLooksBin(looksBytes); } catch { _slots = null; }
            }
            if (_slots == null || _slots.Count == 0)
            {
                _slots = new List<Gf1Look>();
                for (int i = 0; i < Gf1Engine.MAX_SLOTS; i++)
                    _slots.Add(Gf1Engine.MakeNeutralLook(i, "GF1 Lab", "Film Roll " + (i + 1), "FILM", (i + 1).ToString()));
            }
            _origSlots = new List<Gf1Look>(_slots.Count);
            foreach (var s in _slots) _origSlots.Add(s.Clone());
        }

        private Gf1Look CurSlot() { return _slots[_activeIdx]; }

        private void SetStatus(string msg, bool warn = false)
        {
            if (_lblStatus == null) return;
            _lblStatus.Text = "●  " + msg;
            _lblStatus.ForeColor = warn ? Theme.Accent : Theme.Green;
        }

        // ---- Undo / Redo ----
        private void UpdateUndoButtons()
        {
            if (_btnUndo == null) return;
            _btnUndo.Enabled = _undo.Count > 0;
            _btnRedo.Enabled = _redo.Count > 0;
            _btnUndo.Text = _undo.Count > 0 ? string.Format("Undo ({0})", _undo.Count) : "Undo";
            _btnRedo.Text = _redo.Count > 0 ? string.Format("Redo ({0})", _redo.Count) : "Redo";
        }

        private void PushUndo(string label)
        {
            if (_suppressEvents || _slots.Count == 0) return;
            _undo.Add(new UndoEntry { Idx = _activeIdx, Slot = CurSlot().Clone(), Label = label });
            if (_undo.Count > MAX_UNDO) _undo.RemoveAt(0);
            _redo.Clear();
            UpdateUndoButtons();
        }

        private void PerformUndo()
        {
            if (_undo.Count == 0) return;
            var e = _undo[_undo.Count - 1];
            _undo.RemoveAt(_undo.Count - 1);
            _redo.Add(new UndoEntry { Idx = e.Idx, Slot = _slots[e.Idx].Clone(), Label = e.Label });
            _slots[e.Idx] = e.Slot.Clone();
            SelectSlot(e.Idx);
            UpdateUndoButtons();
            SetStatus("Undo: " + e.Label + " (" + _undo.Count + " left)");
        }

        private void PerformRedo()
        {
            if (_redo.Count == 0) return;
            var e = _redo[_redo.Count - 1];
            _redo.RemoveAt(_redo.Count - 1);
            _undo.Add(new UndoEntry { Idx = e.Idx, Slot = _slots[e.Idx].Clone(), Label = e.Label });
            _slots[e.Idx] = e.Slot.Clone();
            SelectSlot(e.Idx);
            UpdateUndoButtons();
            SetStatus("Redo: " + e.Label);
        }

        // ---- Build UI Layout ----
        private void BuildLayout()
        {
            // 1. Top Toolbar
            var top = new Panel { Dock = DockStyle.Top, Height = 48, BackColor = Color.FromArgb(19, 22, 29), Padding = new Padding(12, 8, 12, 8) };
            top.Paint += (s, e) => e.Graphics.DrawLine(new Pen(Theme.Border), 0, top.Height - 1, top.Width, top.Height - 1);

            var lblLogo = new Label
            {
                Text = "GF1", Width = 34, Height = 28, Left = 12, Top = 10,
                BackColor = Theme.Accent, ForeColor = Color.FromArgb(18, 20, 24),
                Font = new Font("Segoe UI", 9.5f, FontStyle.Bold), TextAlign = ContentAlignment.MiddleCenter
            };
            var lblTitle = new Label
            {
                Text = "Lumix GF1 Film Hook Studio", AutoSize = true, Left = 54, Top = 7,
                Font = new Font("Segoe UI", 10.5f, FontStyle.Bold), ForeColor = Theme.Text
            };
            var lblSub = new Label
            {
                Text = "Native Offline Venus Engine HD Control Panel", AutoSize = true, Left = 54, Top = 26,
                Font = new Font("Segoe UI", 7.8f), ForeColor = Theme.Muted
            };
            top.Controls.AddRange(new Control[] { lblLogo, lblTitle, lblSub });

            var flowAct = new FlowLayoutPanel
            {
                Dock = DockStyle.Right, AutoSize = true, FlowDirection = FlowDirection.LeftToRight,
                WrapContents = false, BackColor = Color.Transparent, Padding = new Padding(0, 2, 0, 0)
            };
            _btnUndo = Theme.MakeBtn("Undo"); _btnUndo.Click += (s, e) => PerformUndo();
            _btnRedo = Theme.MakeBtn("Redo"); _btnRedo.Click += (s, e) => PerformRedo();
            var btnPhoto = Theme.MakeBtn("Open Photo"); btnPhoto.Click += (s, e) => OpenPhotoDialog();
            var btnOpenBin = Theme.MakeBtn("Open LOOKS.BIN"); btnOpenBin.Click += (s, e) => OpenLooksBinDialog();
            var btnImp = Theme.MakeBtn("Import .cube/.xmp"); btnImp.Click += (s, e) => { SwitchTab(3); OpenImportDialog(); };
            var btnJpg = Theme.MakeBtn("Save Preview"); btnJpg.Click += (s, e) => SavePreviewDialog();
            var btnExp = Theme.MakeBtn("Export GF1LOOKS.BIN", true); btnExp.Click += (s, e) => ExportLooksBinDialog();
            foreach (var b in new[] { _btnUndo, _btnRedo, btnPhoto, btnOpenBin, btnImp, btnJpg, btnExp })
            {
                b.Margin = new Padding(4, 0, 0, 0);
                flowAct.Controls.Add(b);
            }
            top.Controls.Add(flowAct);

            // 2. Bottom Status Bar
            var status = new Panel { Dock = DockStyle.Bottom, Height = 26, BackColor = Color.FromArgb(13, 15, 19), Padding = new Padding(10, 0, 10, 0) };
            status.Paint += (s, e) => e.Graphics.DrawLine(new Pen(Theme.Border), 0, 0, status.Width, 0);
            _lblStatus = new Label { Dock = DockStyle.Left, AutoSize = true, TextAlign = ContentAlignment.MiddleLeft, Font = new Font("Consolas", 8.5f), ForeColor = Theme.Green, Text = "●  Ready (63 GF1 looks loaded)" };
            _lblStatusRight = new Label { Dock = DockStyle.Right, AutoSize = true, TextAlign = ContentAlignment.MiddleRight, Font = new Font("Consolas", 8.5f), ForeColor = Theme.Muted, Text = "OFFLINE NATIVE EXE | GF1LOOKS.BIN (63 slots, 16,160 B)" };
            status.Controls.Add(_lblStatus);
            status.Controls.Add(_lblStatusRight);

            // 3. Left Panel: 63-Slot Film Roll Strip
            var left = new Panel { Dock = DockStyle.Left, Width = 252, BackColor = Theme.Panel };
            left.Paint += (s, e) => e.Graphics.DrawLine(new Pen(Theme.Border), left.Width - 1, 0, left.Width - 1, left.Height);

            var lHead = new Panel { Dock = DockStyle.Top, Height = 96, Padding = new Padding(8), BackColor = Theme.Panel };
            var lblRolls = new Label { Text = "FILM ROLLS (63)", Left = 8, Top = 10, AutoSize = true, Font = new Font("Segoe UI", 8.5f, FontStyle.Bold), ForeColor = Theme.Text };
            var btnResetSlot = Theme.MakeBtn("Reset Slot", false, 80); btnResetSlot.Height = 23; btnResetSlot.Left = 160; btnResetSlot.Top = 6;
            btnResetSlot.Click += (s, e) =>
            {
                PushUndo("Reset Slot");
                _slots[_activeIdx] = _origSlots[_activeIdx].Clone();
                SelectSlot(_activeIdx);
                SetStatus("Reset Slot #" + (_activeIdx + 1) + " to original");
            };
            _txtSearch = new TextBox
            {
                Left = 8, Top = 36, Width = 232, Height = 24,
                BackColor = Color.FromArgb(13, 15, 19), ForeColor = Theme.Text, BorderStyle = BorderStyle.FixedSingle
            };
            _txtSearch.TextChanged += (s, e) => RefreshSlotList();

            string[] fNames = { "All", "Color", "B&W", "Edited" };
            string[] fKeys  = { "all", "color", "bw", "mod" };
            _filterBtns = new Button[4];
            for (int i = 0; i < 4; i++)
            {
                int idx = i;
                var fb = Theme.MakeBtn(fNames[i], false, 55);
                fb.Height = 22; fb.Left = 8 + i * 59; fb.Top = 66; fb.Font = new Font("Segoe UI", 7.8f, FontStyle.Bold);
                fb.Click += (s, e) => { _filter = fKeys[idx]; UpdateFilterPills(); RefreshSlotList(); };
                _filterBtns[i] = fb;
                lHead.Controls.Add(fb);
            }
            UpdateFilterPills();
            lHead.Controls.AddRange(new Control[] { lblRolls, btnResetSlot, _txtSearch });

            _slotList = new ListBox
            {
                Dock = DockStyle.Fill, BackColor = Theme.Panel, ForeColor = Theme.Text, BorderStyle = BorderStyle.None,
                DrawMode = DrawMode.OwnerDrawFixed, ItemHeight = 38, IntegralHeight = false
            };
            _slotList.DrawItem += DrawSlotListItem;
            _slotList.SelectedIndexChanged += (s, e) =>
            {
                if (_suppressEvents) return;
                if (_slotList.SelectedIndex >= 0 && _slotList.SelectedIndex < _visibleIdx.Count)
                    SelectSlot(_visibleIdx[_slotList.SelectedIndex]);
            };
            left.Controls.Add(_slotList);
            left.Controls.Add(lHead);

            // 4. Right Panel: 5-Tab Inspector
            var right = new Panel { Dock = DockStyle.Right, Width = 424, BackColor = Theme.Panel };
            right.Paint += (s, e) => e.Graphics.DrawLine(new Pen(Theme.Border), 0, 0, 0, right.Height);

            var tabBar = new Panel { Dock = DockStyle.Top, Height = 36, BackColor = Color.FromArgb(18, 21, 28) };
            string[] tNames = { "Tone", "Colour", "12-HSL", "Import", "Canister" };
            _tabBtns = new Button[5];
            _tabPanels = new Panel[5];
            for (int i = 0; i < 5; i++)
            {
                int ti = i;
                var tb = new Button
                {
                    Text = tNames[i], FlatStyle = FlatStyle.Flat, Left = i * 84 + 2, Top = 0, Width = 84, Height = 36,
                    Font = new Font("Segoe UI", 8.5f, FontStyle.Bold), BackColor = Color.Transparent, ForeColor = Theme.Muted, Cursor = Cursors.Hand, TabStop = false
                };
                tb.FlatAppearance.BorderSize = 0;
                tb.Click += (s, e) => SwitchTab(ti);
                _tabBtns[i] = tb;
                tabBar.Controls.Add(tb);

                var tp = new Panel { Dock = DockStyle.Fill, AutoScroll = true, BackColor = Theme.Panel, Padding = new Padding(10), Visible = (i == 0) };
                _tabPanels[i] = tp;
            }
            var tabHost = new Panel { Dock = DockStyle.Fill, BackColor = Theme.Panel };
            foreach (var tp in _tabPanels) tabHost.Controls.Add(tp);
            right.Controls.Add(tabHost);
            right.Controls.Add(tabBar);

            BuildToneTab(_tabPanels[0]);
            BuildColourTab(_tabPanels[1]);
            BuildHslTab(_tabPanels[2]);
            BuildImportTab(_tabPanels[3]);
            BuildCanisterTab(_tabPanels[4]);
            SwitchTab(0);

            // 5. Center Panel: Live Photo Preview + Toolbar + HUD
            var center = new Panel { Dock = DockStyle.Fill, BackColor = Color.FromArgb(11, 13, 17) };

            var pvBar = new Panel { Dock = DockStyle.Top, Height = 38, BackColor = Color.FromArgb(18, 21, 28), Padding = new Padding(8, 6, 8, 6) };
            pvBar.Paint += (s, e) => e.Graphics.DrawLine(new Pen(Theme.Border), 0, pvBar.Height - 1, pvBar.Width, pvBar.Height - 1);
            string[] cmpNames = { "After", "Split", "Before" }, cmpKeys = { "after", "split", "before" };
            _cmpBtns = new Button[3];
            for (int i = 0; i < 3; i++)
            {
                int ci = i;
                var b = Theme.MakeBtn(cmpNames[i], false, 56); b.Height = 24; b.Left = 8 + i * 58; b.Top = 7;
                b.Click += (s, e) => { _compareMode = cmpKeys[ci]; UpdateSegButtons(_cmpBtns, ci); RenderPreviewAll(); };
                _cmpBtns[i] = b; pvBar.Controls.Add(b);
            }
            UpdateSegButtons(_cmpBtns, 1);

            string[] ilNames = { "Day 5500K", "Mixed", "Warm 3200K" };
            double[] ilVals  = { 0.0, 0.5, 1.0 };
            _illumBtns = new Button[3];
            for (int i = 0; i < 3; i++)
            {
                int ii = i;
                var b = Theme.MakeBtn(ilNames[i], false, i == 1 ? 56 : 82); b.Height = 24; b.Left = 198 + (i == 0 ? 0 : i == 1 ? 84 : 142); b.Top = 7;
                b.Click += (s, e) => { _warmBlend = ilVals[ii]; UpdateSegButtons(_illumBtns, ii); RenderPreviewAll(); };
                _illumBtns[i] = b; pvBar.Controls.Add(b);
            }
            UpdateSegButtons(_illumBtns, 0);

            var btnChart = Theme.MakeBtn("Test Chart", false, 84); btnChart.Height = 24; btnChart.Dock = DockStyle.Right;
            btnChart.Click += (s, e) => { LoadSamplePhoto(); SetStatus("Loaded built-in ColorChecker & skin test chart"); };
            pvBar.Controls.Add(btnChart);

            var hud = new Panel { Dock = DockStyle.Bottom, Height = 58, BackColor = Color.FromArgb(18, 21, 28), Padding = new Padding(10, 6, 10, 6) };
            hud.Paint += (s, e) => e.Graphics.DrawLine(new Pen(Theme.Border), 0, 0, hud.Width, 0);
            _hudCan = new CanisterPreviewControl { Left = 10, Top = 6, Width = 44, Height = 46 };
            _lblHudTitle = new Label { Left = 62, Top = 8, Width = 360, Height = 20, Font = new Font("Segoe UI", 9.5f, FontStyle.Bold), ForeColor = Theme.Text };
            _lblHudSub = new Label { Left = 62, Top = 30, Width = 440, Height = 18, Font = new Font("Consolas", 8f), ForeColor = Theme.Muted };
            _hist = new HistogramControl { Dock = DockStyle.Right, Width = 210 };
            hud.Controls.AddRange(new Control[] { _hudCan, _lblHudTitle, _lblHudSub, _hist });

            _preview = new PreviewControl { Dock = DockStyle.Fill };
            _preview.SplitChanged += r =>
            {
                _splitRatio = r;
                if (_compareMode != "split") { _compareMode = "split"; UpdateSegButtons(_cmpBtns, 1); }
                RenderPreviewAll();
            };

            center.Controls.Add(_preview);
            center.Controls.Add(pvBar);
            center.Controls.Add(hud);

            // Add panels in proper docking order
            Controls.Add(center);
            Controls.Add(right);
            Controls.Add(left);
            Controls.Add(top);
            Controls.Add(status);
        }

        private Panel MakeCard(Panel parent, string title, int y, int height)
        {
            var card = new Panel
            {
                Left = 8, Top = y, Width = 386, Height = height,
                BackColor = Theme.Panel2, Padding = new Padding(10, 26, 10, 8)
            };
            card.Paint += (s, e) =>
            {
                using (var pen = new Pen(Theme.Border)) e.Graphics.DrawRectangle(pen, 0, 0, card.Width - 1, card.Height - 1);
                TextRenderer.DrawText(e.Graphics, title.ToUpper(), new Font("Segoe UI", 8f, FontStyle.Bold),
                    new Rectangle(10, 6, card.Width - 20, 18), Color.FromArgb(182, 192, 212), TextFormatFlags.Left);
            };
            parent.Controls.Add(card);
            return card;
        }

        // ---- Tab 1: Tone ----
        private void BuildToneTab(Panel p)
        {
            var c1 = MakeCard(p, "GF1 28-Segment Tone Curve", 8, 294);
            _lblToneSum = new Label { Text = "SUM 512/512", Left = 286, Top = 6, Width = 90, Height = 18, Font = new Font("Consolas", 8f, FontStyle.Bold), ForeColor = Theme.Cyan, TextAlign = ContentAlignment.MiddleRight };
            _toneGraph = new ToneCurveControl { Left = 10, Top = 28, Width = 366, Height = 214 };
            _toneGraph.DragStarted += (s, e) => PushUndo("Tone Curve Drag");
            _toneGraph.KnotDragged += (k, ny) =>
            {
                double t = (double)k / (_toneGraph.Knots.Length - 1);
                var noKnot = Gf1Engine.ShapeToneCurve(ReadToneParams(false), _toneBaseFn);
                double baseAt = noKnot(Gf1Engine.StdToneInv(t));
                _toneGraph.Knots[k] = Gf1Engine.Clamp(ny - baseAt, -0.35, 0.35);
                ApplyToneFromUI();
            };

            _cmbBaseCurve = new ComboBox { Left = 10, Top = 252, Width = 254, DropDownStyle = ComboBoxStyle.DropDownList, BackColor = Theme.Bg, ForeColor = Theme.Text, FlatStyle = FlatStyle.Flat };
            _cmbBaseCurve.Items.AddRange(new object[] { "Base: Current Slot Curve", "Base: GF1 Standard", "Base: Linear Sensor", "Base: Filmic Soft S-Curve", "Base: Slide Punch Contrast", "Base: Faded Matte Print" });
            _cmbBaseCurve.SelectedIndex = 0;
            _cmbBaseCurve.SelectedIndexChanged += (s, e) =>
            {
                if (_suppressEvents) return;
                string[] kinds = { "current", "std", "linear", "soft", "punch", "matte" };
                PushUndo("Change Base Curve");
                CaptureToneBaseline(kinds[_cmbBaseCurve.SelectedIndex]);
                ResetToneSlidersUI();
                ApplyToneFromUI();
            };
            var btnRstTone = Theme.MakeBtn("Reset Tone", false, 102); btnRstTone.Left = 274; btnRstTone.Top = 250; btnRstTone.Height = 26;
            btnRstTone.Click += (s, e) => { PushUndo("Reset Tone"); CaptureToneBaseline("std"); ResetToneSlidersUI(); ApplyToneFromUI(); SetStatus("Reset tone curve to GF1 Standard"); };
            c1.Controls.AddRange(new Control[] { _lblToneSum, _toneGraph, _cmbBaseCurve, btnRstTone });

            var c2 = MakeCard(p, "Tone Shaping (GF1 Hardware Curve)", 312, 246);
            _slExp = new StudioSlider("Exposure", -1.5, 1.5, 0, 0.02, "0.00");
            _slCon = new StudioSlider("Contrast", 0.55, 1.75, 1.0, 0.01, "0.00");
            _slPiv = new StudioSlider("Contrast Pivot", 0.25, 0.68, 0.45, 0.01, "0.00");
            _slBlk = new StudioSlider("Blacks / Lift", -0.08, 0.18, 0, 0.005, "0.000");
            _slShd = new StudioSlider("Shadows / Toe", -1, 1, 0, 0.02, "0.00");
            _slMid = new StudioSlider("Midtones", 0.65, 1.5, 1.0, 0.01, "0.00");
            _slHi  = new StudioSlider("Highlights", -1, 1, 0, 0.02, "0.00");
            _slWht = new StudioSlider("Whites / Peak", 0.82, 1.0, 1.0, 0.005, "0.000");
            var tSliders = new[] { _slExp, _slCon, _slPiv, _slBlk, _slShd, _slMid, _slHi, _slWht };
            for (int i = 0; i < tSliders.Length; i++)
            {
                tSliders[i].SetBounds(10, 30 + i * 26, 366, 24);
                tSliders[i].DragStarted += (s, e) => PushUndo("Tone Edit");
                tSliders[i].ValueChanged += (s, e) => { if (!_suppressEvents) ApplyToneFromUI(); };
                c2.Controls.Add(tSliders[i]);
            }
        }

        // ---- Tab 2: Colour & Matrix ----
        private void BuildColourTab(Panel p)
        {
            var c1 = MakeCard(p, "Colour Mode & Illuminant", 8, 126);
            var btnRstCol = Theme.MakeBtn("Reset Matrix", false, 96); btnRstCol.Height = 22; btnRstCol.Left = 280; btnRstCol.Top = 4;
            btnRstCol.Click += (s, e) =>
            {
                PushUndo("Reset Colour Matrix");
                var lk = CurSlot();
                lk.MatDay = (short[])Gf1Engine.StdRef.MatDay.Clone();
                lk.MatWarm = (short[])Gf1Engine.StdRef.MatWarm.Clone();
                lk.HueDayA = (sbyte[])Gf1Engine.StdRef.HueDayA.Clone();
                lk.HueDayB = (sbyte[])Gf1Engine.StdRef.HueDayB.Clone();
                lk.HueWarmA = (sbyte[])Gf1Engine.StdRef.HueWarmA.Clone();
                lk.HueWarmB = (sbyte[])Gf1Engine.StdRef.HueWarmB.Clone();
                lk.Modified = true;
                SelectSlot(_activeIdx);
            };
            _chkMono = new CheckBox { Text = "Monochrome (True Hardware B&W)", Left = 12, Top = 30, Width = 280, ForeColor = Theme.Text, Font = new Font("Segoe UI", 8.5f, FontStyle.Bold) };
            _chkMono.CheckedChanged += (s, e) => { if (!_suppressEvents) { PushUndo("Toggle Monochrome"); ApplyColourFromUI(); } };

            _pnlBwFilter = new Panel { Left = 10, Top = 56, Width = 366, Height = 26, Visible = false };
            string[] bwNames = { "Std", "Yellow", "Orange", "Red", "Green" };
            double[,] bwPresets = { { 1.05, 0, 0 }, { 1.14, -0.05, 0.08 }, { 1.24, -0.15, 0.12 }, { 1.38, -0.28, 0.15 }, { 1.08, 0.18, -0.10 } };
            for (int i = 0; i < 5; i++)
            {
                int bi = i;
                var b = Theme.MakeBtn(bwNames[i], false, 68); b.Height = 22; b.Left = i * 73; b.Top = 2;
                b.Click += (s, e) =>
                {
                    PushUndo("B&W Filter: " + bwNames[bi]);
                    CaptureToneBaseline("std"); ResetToneSlidersUI();
                    _suppressEvents = true;
                    _slCon.Value = bwPresets[bi, 0]; _slShd.Value = bwPresets[bi, 1]; _slHi.Value = bwPresets[bi, 2];
                    _suppressEvents = false;
                    ApplyToneFromUI();
                };
                _pnlBwFilter.Controls.Add(b);
            }

            string[] mtNames = { "Day + Warm", "Day Only", "Warm Only" }, mtKeys = { "both", "day", "warm" };
            _matTgtBtns = new Button[3];
            for (int i = 0; i < 3; i++)
            {
                int mi = i;
                var b = Theme.MakeBtn(mtNames[i], false, 118); b.Height = 24; b.Left = 10 + i * 124; b.Top = 90;
                b.Click += (s, e) => { _matTarget = mtKeys[mi]; UpdateSegButtons(_matTgtBtns, mi); };
                _matTgtBtns[i] = b; c1.Controls.Add(b);
            }
            UpdateSegButtons(_matTgtBtns, 0);
            c1.Controls.AddRange(new Control[] { btnRstCol, _chkMono, _pnlBwFilter });

            _pnlColSliders = MakeCard(p, "Global Colour & Balance", 144, 296);
            _slSat  = new StudioSlider("Saturation", 0, 180, 100, 1, "0'%'");
            _slHue  = new StudioSlider("Global Hue", -30, 30, 0, 0.5, "0.0'°'");
            _slWarm = new StudioSlider("Warmth (B<>A)", -100, 100, 0, 1, "0");
            _slTint = new StudioSlider("Tint (G<>M)", -100, 100, 0, 1, "0");
            _slCrP  = new StudioSlider("Red Axis (Cr+)", 30, 170, 100, 1, "0'%'");
            _slCrN  = new StudioSlider("Cyan Axis (Cr-)", 30, 170, 100, 1, "0'%'");
            _slCbP  = new StudioSlider("Blue Axis (Cb+)", 30, 170, 100, 1, "0'%'");
            _slCbN  = new StudioSlider("Yellow (Cb-)", 30, 170, 100, 1, "0'%'");
            _slXrb  = new StudioSlider("Cross R -> B", -60, 60, 0, 1, "0");
            _slXbr  = new StudioSlider("Cross B -> R", -60, 60, 0, 1, "0");
            var cSliders = new[] { _slSat, _slHue, _slWarm, _slTint, _slCrP, _slCrN, _slCbP, _slCbN, _slXrb, _slXbr };
            for (int i = 0; i < cSliders.Length; i++)
            {
                cSliders[i].SetBounds(10, 30 + i * 26, 366, 24);
                cSliders[i].DragStarted += (s, e) => PushUndo("Colour Edit");
                cSliders[i].ValueChanged += (s, e) => { if (!_suppressEvents) ApplyColourFromUI(); };
                _pnlColSliders.Controls.Add(cSliders[i]);
            }

            var c3 = MakeCard(p, "Matrix Sent to GF1 ISP (8 x int16)", 450, 232);
            string[] mLabels = { "cCr1", "cCr2", "cCb1", "cCb2", "gCr1", "gCr2", "gCb1", "gCb2" };
            var lblD = new Label { Text = "Daylight Matrix (+0x14):", Left = 10, Top = 28, AutoSize = true, ForeColor = Theme.Muted, Font = new Font("Consolas", 8f) };
            var lblW = new Label { Text = "Warm / Tungsten Matrix (+0x18):", Left = 10, Top = 128, AutoSize = true, ForeColor = Theme.Muted, Font = new Font("Consolas", 8f) };
            c3.Controls.AddRange(new Control[] { lblD, lblW });
            for (int i = 0; i < 8; i++)
            {
                int k = i, col = i % 4, row = i / 4;
                AddMatCell(c3, mLabels[i], 10 + col * 92, 46 + row * 40, _numMatDay, k, true);
                AddMatCell(c3, mLabels[i], 10 + col * 92, 146 + row * 40, _numMatWarm, k, false);
            }
        }

        private void AddMatCell(Panel parent, string lbl, int x, int y, NumericUpDown[] arr, int k, bool isDay)
        {
            var lb = new Label { Text = lbl, Left = x, Top = y, Width = 84, Height = 14, Font = new Font("Consolas", 7.5f), ForeColor = Theme.Muted };
            var nud = new NumericUpDown
            {
                Left = x, Top = y + 14, Width = 84, Minimum = -256, Maximum = 256,
                BackColor = Theme.Bg, ForeColor = Theme.Text, BorderStyle = BorderStyle.FixedSingle, Font = new Font("Consolas", 8.5f)
            };
            nud.ValueChanged += (s, e) =>
            {
                if (_suppressEvents) return;
                PushUndo("Raw Matrix Edit");
                if (isDay) CurSlot().MatDay[k] = (short)nud.Value; else CurSlot().MatWarm[k] = (short)nud.Value;
                CurSlot().Modified = true;
                RefreshSlotList();
                RenderPreviewAll();
            };
            arr[k] = nud;
            parent.Controls.AddRange(new Control[] { lb, nud });
        }

        // ---- Tab 3: 12-Sector HSL ----
        private void BuildHslTab(Panel p)
        {
            var c1 = MakeCard(p, "GF1 12-Sector Colour Wheel (MMIO 0x9C002032)", 8, 308);
            var btnRstH = Theme.MakeBtn("Reset 12-HSL", false, 96); btnRstH.Height = 22; btnRstH.Left = 280; btnRstH.Top = 4;
            btnRstH.Click += (s, e) => { ApplyHslPreset("neutral"); Array.Clear(_lumaOffsets, 0, 12); };

            _wheel = new ColorWheelControl { Left = 83, Top = 30, Width = 220, Height = 210 };
            _wheel.SectorSelected += sec => { _activeSector = sec; SyncHslControls(); };

            string[] htNames = { "Day+Warm", "Day", "Warm" }, htKeys = { "both", "day", "warm" };
            _hslTgtBtns = new Button[3];
            for (int i = 0; i < 3; i++)
            {
                int hi = i;
                var b = Theme.MakeBtn(htNames[i], false, i == 0 ? 78 : 54); b.Height = 24; b.Left = 10 + (i == 0 ? 0 : i == 1 ? 80 : 136); b.Top = 248;
                b.Click += (s, e) => { _hslTarget = htKeys[hi]; UpdateSegButtons(_hslTgtBtns, hi); SyncHslControls(); };
                _hslTgtBtns[i] = b; c1.Controls.Add(b);
            }
            UpdateSegButtons(_hslTgtBtns, 0);

            var cmbPreset = new ComboBox { Left = 200, Top = 248, Width = 176, DropDownStyle = ComboBoxStyle.DropDownList, BackColor = Theme.Bg, ForeColor = Theme.Text, FlatStyle = FlatStyle.Flat };
            cmbPreset.Items.AddRange(new object[] { "Quick Color Mix...", "GF1 Standard", "Kodak Warm Skin", "Fuji Teal & Green", "Classic Neg Shift", "Velvia Vivid", "Muted Cinema" });
            cmbPreset.SelectedIndex = 0;
            cmbPreset.SelectedIndexChanged += (s, e) =>
            {
                if (cmbPreset.SelectedIndex <= 0) return;
                string[] pk = { "", "neutral", "kodak", "fuji", "classicneg", "vivid", "muted" };
                ApplyHslPreset(pk[cmbPreset.SelectedIndex]);
                cmbPreset.SelectedIndex = 0;
            };
            var lblHint = new Label { Text = "Click any color node on the wheel or chip below to tune.", Left = 10, Top = 280, Width = 366, Height = 18, ForeColor = Theme.Muted, Font = new Font("Segoe UI", 8f) };
            c1.Controls.AddRange(new Control[] { btnRstH, _wheel, cmbPreset, lblHint });

            var c2 = MakeCard(p, "12-Band Hue / Saturation / Lightness", 326, 224);
            for (int i = 0; i < 12; i++)
            {
                int si = i, col = i % 6, row = i / 6;
                var sec = Gf1Engine.Sectors[i];
                var b = new Button
                {
                    Text = sec.Name.Substring(0, 3), Left = 10 + col * 61, Top = 30 + row * 30, Width = 58, Height = 25,
                    FlatStyle = FlatStyle.Flat, BackColor = Color.FromArgb(18, 21, 28), ForeColor = sec.Color,
                    Font = new Font("Segoe UI", 7.8f, FontStyle.Bold), Cursor = Cursors.Hand, TabStop = false
                };
                b.FlatAppearance.BorderColor = Theme.Border;
                b.Click += (s, e) => { _activeSector = si; SyncHslControls(); };
                _secChipBtns[i] = b;
                c2.Controls.Add(b);
            }
            _lblSecTitle = new Label { Left = 10, Top = 96, Width = 250, Height = 20, Font = new Font("Segoe UI", 9f, FontStyle.Bold), ForeColor = Theme.Text };
            var btnRstSec = Theme.MakeBtn("Reset Band", false, 90); btnRstSec.Height = 22; btnRstSec.Left = 286; btnRstSec.Top = 94;
            btnRstSec.Click += (s, e) =>
            {
                PushUndo("Reset Sector " + Gf1Engine.Sectors[_activeSector].Name);
                SetSectorVal(_activeSector, true, Gf1Engine.StdRef.HueDayA[_activeSector]);
                SetSectorVal(_activeSector, false, Gf1Engine.StdRef.HueDayB[_activeSector]);
                _lumaOffsets[_activeSector] = 0;
                SyncHslControls();
                RenderPreviewAll();
            };
            _slSecB = new StudioSlider("Hue Shift (B)", -64, 64, 0, 1, "0"); _slSecB.SetBounds(10, 126, 366, 24);
            _slSecA = new StudioSlider("Saturation (A)", -64, 96, 0, 1, "0"); _slSecA.SetBounds(10, 154, 366, 24);
            _slSecL = new StudioSlider("Lightness *", -50, 50, 0, 1, "0"); _slSecL.SetBounds(10, 182, 366, 24);
            _slSecB.DragStarted += (s, e) => PushUndo("12-HSL Hue");
            _slSecA.DragStarted += (s, e) => PushUndo("12-HSL Sat");
            _slSecB.ValueChanged += (s, e) => { if (!_suppressEvents) { SetSectorVal(_activeSector, false, (sbyte)_slSecB.Value); RenderPreviewAll(); } };
            _slSecA.ValueChanged += (s, e) => { if (!_suppressEvents) { SetSectorVal(_activeSector, true, (sbyte)_slSecA.Value); RenderPreviewAll(); } };
            _slSecL.ValueChanged += (s, e) => { if (!_suppressEvents) { _lumaOffsets[_activeSector] = _slSecL.Value / 100.0; RenderPreviewAll(); } };
            c2.Controls.AddRange(new Control[] { _lblSecTitle, btnRstSec, _slSecB, _slSecA, _slSecL });
        }

        // ---- Tab 4: Import (.cube / .xmp) ----
        private void BuildImportTab(Panel p)
        {
            var c1 = MakeCard(p, "Import .CUBE LUT or .XMP Lightroom Preset", 8, 360);
            var btnPick = Theme.MakeBtn("Browse .cube / .xmp File  (or Drag & Drop anywhere)", true, 366);
            btnPick.Left = 10; btnPick.Top = 32; btnPick.Height = 36;
            btnPick.Click += (s, e) => OpenImportDialog();

            _slImpStr = new StudioSlider("Fit Strength", 10, 100, 100, 5, "0'%'");
            _slImpStr.SetBounds(10, 78, 366, 24);
            _slImpStr.DragStarted += (s, e) => PushUndo("Adjust Import Strength");
            _slImpStr.ValueChanged += (s, e) => { if (!_suppressEvents && _lastImport != null) ApplyCurrentImport(false); };

            _chkImpRename = new CheckBox { Text = "Auto-name slot from imported file", Checked = true, Left = 12, Top = 108, Width = 340, ForeColor = Theme.Text };
            _txtImpReport = new TextBox
            {
                Left = 10, Top = 138, Width = 366, Height = 208, Multiline = true, ReadOnly = true, ScrollBars = ScrollBars.Vertical,
                BackColor = Color.FromArgb(13, 20, 17), ForeColor = Color.FromArgb(183, 240, 209),
                BorderStyle = BorderStyle.FixedSingle, Font = new Font("Consolas", 8.5f),
                Text = "Ready.\r\n\r\nSupported formats:\r\n- Adobe .cube 1D & 3D LUTs (17x17x17, 33x33x33, 65x65x65)\r\n- Lightroom / Camera Raw .xmp presets (Tone, Curves, Temp/Tint, 8-band HSL, Calibration, Split Toning, B&W)\r\n\r\nImports map automatically onto GF1's 70B Tone Curve, Day/Warm Colour Matrix, and 12-Sector Hue/Chroma tables."
            };
            c1.Controls.AddRange(new Control[] { btnPick, _slImpStr, _chkImpRename, _txtImpReport });
        }

        // ---- Tab 5: Canister & Slot ----
        private void BuildCanisterTab(Panel p)
        {
            var c1 = MakeCard(p, "GF1 LCD 35mm Canister Preview", 8, 336);
            _bigCan = new CanisterPreviewControl { Left = 123, Top = 30, Width = 140, Height = 154, ShowLabels = true };
            _txtBrand = AddTextField(c1, "Brand (max 15)", 10, 194, 178, 15);
            _cmbCanStyle = new ComboBox { Left = 198, Top = 210, Width = 178, DropDownStyle = ComboBoxStyle.DropDownList, BackColor = Theme.Bg, ForeColor = Theme.Text, FlatStyle = FlatStyle.Flat };
            _cmbCanStyle.Items.AddRange(new object[] { "Auto Style", "Cream + Cyan Alt" });
            c1.Controls.Add(new Label { Text = "Canister Style", Left = 198, Top = 194, AutoSize = true, ForeColor = Theme.Muted, Font = new Font("Segoe UI", 8f) });
            _txtName = AddTextField(c1, "Film Name (max 31)", 10, 240, 366, 31);
            _txtL1   = AddTextField(c1, "Canister Line 1 (6 chars)", 10, 286, 178, 15);
            _txtL2   = AddTextField(c1, "Canister Line 2 (6 chars)", 198, 286, 178, 15);

            _txtBrand.TextChanged += (s, e) => { if (!_suppressEvents) { CurSlot().Brand = _txtBrand.Text; CurSlot().Modified = true; RefreshSlotList(); RenderPreviewAll(); } };
            _txtName.TextChanged  += (s, e) => { if (!_suppressEvents) { CurSlot().Name = _txtName.Text; CurSlot().Modified = true; RefreshSlotList(); RenderPreviewAll(); } };
            _txtL1.TextChanged    += (s, e) => { if (!_suppressEvents) { CurSlot().Label1 = _txtL1.Text; CurSlot().Modified = true; _bigCan.Invalidate(); } };
            _txtL2.TextChanged    += (s, e) => { if (!_suppressEvents) { CurSlot().Label2 = _txtL2.Text; CurSlot().Modified = true; _bigCan.Invalidate(); } };
            _cmbCanStyle.SelectedIndexChanged += (s, e) => { if (!_suppressEvents) { PushUndo("Canister Style"); CurSlot().CanisterPal[1] = (byte)(_cmbCanStyle.SelectedIndex == 1 ? 7 : 0); CurSlot().Modified = true; RefreshSlotList(); RenderPreviewAll(); } };
            c1.Controls.AddRange(new Control[] { _bigCan, _cmbCanStyle });

            var c2 = MakeCard(p, "Slot Operations", 354, 118);
            _cmbCopyFrom = new ComboBox { Left = 10, Top = 32, Width = 248, DropDownStyle = ComboBoxStyle.DropDownList, BackColor = Theme.Bg, ForeColor = Theme.Text, FlatStyle = FlatStyle.Flat };
            var btnCopy = Theme.MakeBtn("Copy Into Here", false, 112); btnCopy.Left = 264; btnCopy.Top = 30; btnCopy.Height = 26;
            btnCopy.Click += (s, e) =>
            {
                if (_cmbCopyFrom.SelectedIndex >= 0)
                {
                    PushUndo("Copy Slot #" + (_cmbCopyFrom.SelectedIndex + 1));
                    var cp = _slots[_cmbCopyFrom.SelectedIndex].Clone();
                    cp.Id = (ushort)_activeIdx; cp.Modified = true;
                    _slots[_activeIdx] = cp;
                    SelectSlot(_activeIdx);
                }
            };
            var btnBlankC = Theme.MakeBtn("Blank Color Slot", false, 178); btnBlankC.Left = 10; btnBlankC.Top = 70;
            btnBlankC.Click += (s, e) => { PushUndo("Blank Color Slot"); _slots[_activeIdx] = Gf1Engine.MakeNeutralLook(_activeIdx, "Custom", "Color " + (_activeIdx + 1), "COLOR", (_activeIdx + 1).ToString()); _slots[_activeIdx].Modified = true; SelectSlot(_activeIdx); };
            var btnBlankM = Theme.MakeBtn("Blank B&W Slot", false, 178); btnBlankM.Left = 198; btnBlankM.Top = 70;
            btnBlankM.Click += (s, e) =>
            {
                PushUndo("Blank B&W Slot");
                var m = Gf1Engine.MakeNeutralLook(_activeIdx, "Custom", "Mono " + (_activeIdx + 1), "MONO", (_activeIdx + 1).ToString());
                Array.Clear(m.MatDay, 0, 8); Array.Clear(m.MatWarm, 0, 8);
                Array.Clear(m.HueDayA, 0, 12); Array.Clear(m.HueDayB, 0, 12);
                Array.Clear(m.HueWarmA, 0, 12); Array.Clear(m.HueWarmB, 0, 12);
                m.Modified = true; _slots[_activeIdx] = m; SelectSlot(_activeIdx);
            };
            c2.Controls.AddRange(new Control[] { _cmbCopyFrom, btnCopy, btnBlankC, btnBlankM });
        }

        private TextBox AddTextField(Panel parent, string lbl, int x, int y, int w, int maxLen)
        {
            parent.Controls.Add(new Label { Text = lbl, Left = x, Top = y, AutoSize = true, ForeColor = Theme.Muted, Font = new Font("Segoe UI", 8f) });
            var tb = new TextBox { Left = x, Top = y + 16, Width = w, MaxLength = maxLen, BackColor = Theme.Bg, ForeColor = Theme.Text, BorderStyle = BorderStyle.FixedSingle };
            parent.Controls.Add(tb);
            return tb;
        }

        private void SwitchTab(int idx)
        {
            for (int i = 0; i < 5; i++)
            {
                _tabPanels[i].Visible = (i == idx);
                _tabBtns[i].ForeColor = (i == idx) ? Theme.Accent : Theme.Muted;
                _tabBtns[i].BackColor = (i == idx) ? Color.FromArgb(30, 34, 44) : Color.Transparent;
            }
        }

        private void UpdateFilterPills()
        {
            string[] fKeys = { "all", "color", "bw", "mod" };
            for (int i = 0; i < 4; i++)
            {
                bool act = _filter == fKeys[i];
                _filterBtns[i].BackColor = act ? Theme.AccentDim : Theme.Panel2;
                _filterBtns[i].ForeColor = act ? Theme.Accent : Theme.Muted;
                _filterBtns[i].FlatAppearance.BorderColor = act ? Theme.Accent : Theme.Border;
            }
        }

        private void UpdateSegButtons(Button[] btns, int active)
        {
            for (int i = 0; i < btns.Length; i++)
            {
                bool act = i == active;
                btns[i].BackColor = act ? Theme.AccentDim : Theme.Panel2;
                btns[i].ForeColor = act ? Theme.Accent : Theme.Muted;
                btns[i].FlatAppearance.BorderColor = act ? Theme.Accent : Theme.Border;
            }
        }

        // ---- Slot List Owner Draw ----
        private void RefreshSlotList()
        {
            _suppressEvents = true;
            _visibleIdx.Clear();
            string q = (_txtSearch != null ? _txtSearch.Text.Trim().ToLowerInvariant() : "");
            _slotList.BeginUpdate();
            _slotList.Items.Clear();
            int selPos = -1;
            for (int i = 0; i < _slots.Count; i++)
            {
                var s = _slots[i];
                bool mono = Gf1Engine.IsMono(s);
                if (_filter == "color" && mono) continue;
                if (_filter == "bw" && !mono) continue;
                if (_filter == "mod" && !s.Modified) continue;
                if (q.Length > 0 && !(string.Format("{0} {1} {2} {3} {4}", i + 1, s.Brand, s.Name, s.Label1, s.Label2).ToLowerInvariant().Contains(q))) continue;
                if (i == _activeIdx) selPos = _visibleIdx.Count;
                _visibleIdx.Add(i);
                _slotList.Items.Add(i);
            }
            if (selPos >= 0) _slotList.SelectedIndex = selPos;
            _slotList.EndUpdate();

            if (_cmbCopyFrom != null && _cmbCopyFrom.Items.Count != _slots.Count)
            {
                _cmbCopyFrom.Items.Clear();
                for (int i = 0; i < _slots.Count; i++)
                    _cmbCopyFrom.Items.Add(string.Format("#{0:D2} {1} {2}", i + 1, _slots[i].Brand, _slots[i].Name));
                if (_cmbCopyFrom.Items.Count > 0) _cmbCopyFrom.SelectedIndex = 0;
            }
            _suppressEvents = false;
        }

        private void DrawSlotListItem(object sender, DrawItemEventArgs e)
        {
            if (e.Index < 0 || e.Index >= _visibleIdx.Count) return;
            int idx = _visibleIdx[e.Index];
            var s = _slots[idx];
            bool sel = idx == _activeIdx;
            var g = e.Graphics;
            var rc = e.Bounds;
            using (var br = new SolidBrush(sel ? Theme.AccentDim : Theme.Panel)) g.FillRectangle(br, rc);
            if (sel) using (var pen = new Pen(Theme.Accent)) g.DrawRectangle(pen, rc.X + 2, rc.Y + 1, rc.Width - 5, rc.Height - 3);

            TextRenderer.DrawText(g, (idx + 1).ToString("D2"), new Font("Consolas", 8.5f, sel ? FontStyle.Bold : FontStyle.Regular),
                new Rectangle(rc.X + 6, rc.Y, 24, rc.Height), sel ? Theme.Accent : Theme.Muted, TextFormatFlags.VerticalCenter | TextFormatFlags.Right);

            Color body, band, fg;
            Gf1Engine.GetCanisterColors(s, out body, out band, out fg);
            using (var brB = new SolidBrush(body)) g.FillRectangle(brB, rc.X + 36, rc.Y + 7, 16, 17);
            using (var brD = new SolidBrush(band)) g.FillRectangle(brD, rc.X + 36, rc.Y + 24, 16, 6);
            g.DrawRectangle(Pens.Black, rc.X + 36, rc.Y + 7, 16, 23);

            TextRenderer.DrawText(g, s.Name, new Font("Segoe UI", 8.5f, FontStyle.Bold),
                new Rectangle(rc.X + 58, rc.Y + 4, rc.Width - 102, 16), Theme.Text, TextFormatFlags.Left | TextFormatFlags.EndEllipsis);
            TextRenderer.DrawText(g, s.Brand, new Font("Segoe UI", 7.5f),
                new Rectangle(rc.X + 58, rc.Y + 20, rc.Width - 102, 14), Theme.Muted, TextFormatFlags.Left | TextFormatFlags.EndEllipsis);

            string badge = s.Modified ? "MOD" : (Gf1Engine.IsMono(s) ? "B&W" : "");
            if (badge.Length > 0)
            {
                TextRenderer.DrawText(g, badge, new Font("Consolas", 7.5f, FontStyle.Bold),
                    new Rectangle(rc.Right - 40, rc.Y, 34, rc.Height),
                    s.Modified ? Theme.Green : Theme.Muted, TextFormatFlags.VerticalCenter | TextFormatFlags.Right);
            }
        }

        // ---- Slot Selection & Sync ----
        private void SelectSlot(int idx)
        {
            _activeIdx = Gf1Engine.ClampInt(idx, 0, _slots.Count - 1);
            _suppressEvents = true;
            CaptureToneBaseline("current");
            ResetToneSlidersUI();
            CaptureColourBaseline();
            ResetColourSlidersUI();
            Array.Clear(_lumaOffsets, 0, 12);
            SyncMatrixInputs();
            SyncHslControls();
            SyncCanisterInputs();
            _suppressEvents = false;
            RefreshSlotList();
            RenderPreviewAll();
        }

        private void CaptureToneBaseline(string kind)
        {
            _toneBaseKind = kind;
            var s = CurSlot();
            if (kind == "current") { double[] xs, ys; Gf1Engine.DecodeTone(s.ToneWidths, s.ToneDeltas, out xs, out ys); _toneBaseFn = x => Gf1Engine.Interp1(x, xs, ys); }
            else if (kind == "std") _toneBaseFn = Gf1Engine.StdToneFwd;
            else if (kind == "linear") _toneBaseFn = x => x;
            else if (kind == "soft") _toneBaseFn = Gf1Engine.ShapeToneCurve(new ToneParams { Contrast = 1.08, Pivot = 0.46, Shadows = 0.15, Highlights = -0.25 }, Gf1Engine.StdToneFwd);
            else if (kind == "punch") _toneBaseFn = Gf1Engine.ShapeToneCurve(new ToneParams { Contrast = 1.28, Pivot = 0.44, Shadows = -0.2, Highlights = -0.15 }, Gf1Engine.StdToneFwd);
            else _toneBaseFn = Gf1Engine.ShapeToneCurve(new ToneParams { Contrast = 1.05, Blacks = 0.045, Highlights = -0.35, Whites = 0.96 }, Gf1Engine.StdToneFwd);
            Array.Clear(_toneGraph.Knots, 0, _toneGraph.Knots.Length);
        }

        private void ResetToneSlidersUI()
        {
            bool prev = _suppressEvents; _suppressEvents = true;
            string[] kinds = { "current", "std", "linear", "soft", "punch", "matte" };
            int ki = Array.IndexOf(kinds, _toneBaseKind);
            if (ki >= 0) _cmbBaseCurve.SelectedIndex = ki;
            _slExp.Value = 0; _slCon.Value = 1; _slPiv.Value = 0.45; _slBlk.Value = 0;
            _slShd.Value = 0; _slMid.Value = 1; _slHi.Value = 0; _slWht.Value = 1;
            _suppressEvents = prev;
        }

        private ToneParams ReadToneParams(bool includeKnots)
        {
            return new ToneParams
            {
                Exposure = _slExp.Value, Contrast = _slCon.Value, Pivot = _slPiv.Value,
                Blacks = _slBlk.Value, Shadows = _slShd.Value, Midtones = _slMid.Value,
                Highlights = _slHi.Value, Whites = _slWht.Value,
                Knots = includeKnots ? _toneGraph.Knots : null
            };
        }

        private void ApplyToneFromUI()
        {
            var s = CurSlot();
            var fn = Gf1Engine.ShapeToneCurve(ReadToneParams(true), _toneBaseFn);
            s.ToneDeltas = Gf1Engine.EncodeTone(fn, s.ToneWidths);
            s.Modified = true;
            RefreshSlotList();
            RenderPreviewAll();
        }

        private void CaptureColourBaseline()
        {
            var s = CurSlot();
            bool mono = Gf1Engine.IsMono(s);
            _colBaseDay = mono ? (short[])Gf1Engine.StdRef.MatDay.Clone() : (short[])s.MatDay.Clone();
            _colBaseWarm = mono ? (short[])Gf1Engine.StdRef.MatWarm.Clone() : (short[])s.MatWarm.Clone();
        }

        private void ResetColourSlidersUI()
        {
            bool prev = _suppressEvents; _suppressEvents = true;
            bool mono = Gf1Engine.IsMono(CurSlot());
            _chkMono.Checked = mono;
            _pnlBwFilter.Visible = mono;
            _pnlColSliders.Enabled = !mono;
            _slSat.Value = 100; _slHue.Value = 0; _slWarm.Value = 0; _slTint.Value = 0;
            _slCrP.Value = 100; _slCrN.Value = 100; _slCbP.Value = 100; _slCbN.Value = 100;
            _slXrb.Value = 0; _slXbr.Value = 0;
            _suppressEvents = prev;
        }

        private void ApplyColourFromUI()
        {
            var s = CurSlot();
            bool mono = _chkMono.Checked;
            _pnlBwFilter.Visible = mono;
            _pnlColSliders.Enabled = !mono;
            if (mono)
            {
                Array.Clear(s.MatDay, 0, 8); Array.Clear(s.MatWarm, 0, 8);
                Array.Clear(s.HueDayA, 0, 12); Array.Clear(s.HueDayB, 0, 12);
                Array.Clear(s.HueWarmA, 0, 12); Array.Clear(s.HueWarmB, 0, 12);
            }
            else
            {
                var cp = new ColourParams
                {
                    Mono = false, Sat = _slSat.Value, Hue = _slHue.Value, Warmth = _slWarm.Value, Tint = _slTint.Value,
                    CrPos = _slCrP.Value, CrNeg = _slCrN.Value, CbPos = _slCbP.Value, CbNeg = _slCbN.Value,
                    CrossRB = _slXrb.Value, CrossBR = _slXbr.Value
                };
                if (_matTarget == "both" || _matTarget == "day") s.MatDay = Gf1Engine.BuildMatrixFromControls(cp, _colBaseDay);
                if (_matTarget == "both" || _matTarget == "warm") s.MatWarm = Gf1Engine.BuildMatrixFromControls(cp, _colBaseWarm);
            }
            s.Modified = true;
            _suppressEvents = true; SyncMatrixInputs(); SyncHslControls(); _suppressEvents = false;
            RefreshSlotList();
            RenderPreviewAll();
        }

        private void SyncMatrixInputs()
        {
            var s = CurSlot();
            for (int i = 0; i < 8; i++)
            {
                _numMatDay[i].Value = Gf1Engine.ClampInt(s.MatDay[i], -256, 256);
                _numMatWarm[i].Value = Gf1Engine.ClampInt(s.MatWarm[i], -256, 256);
            }
        }

        private void SyncHslControls()
        {
            var s = CurSlot();
            bool useWarm = _hslTarget == "warm";
            _wheel.ArrA = useWarm ? s.HueWarmA : s.HueDayA;
            _wheel.ArrB = useWarm ? s.HueWarmB : s.HueDayB;
            _wheel.StdA = useWarm ? Gf1Engine.StdRef.HueWarmA : Gf1Engine.StdRef.HueDayA;
            _wheel.StdB = useWarm ? Gf1Engine.StdRef.HueWarmB : Gf1Engine.StdRef.HueDayB;
            _wheel.ActiveSector = _activeSector;
            _wheel.Invalidate();

            for (int i = 0; i < 12; i++)
            {
                bool act = i == _activeSector;
                _secChipBtns[i].BackColor = act ? Color.FromArgb(44, 52, 68) : Color.FromArgb(18, 21, 28);
                _secChipBtns[i].FlatAppearance.BorderColor = act ? Color.White : Theme.Border;
            }
            var sec = Gf1Engine.Sectors[_activeSector];
            _lblSecTitle.Text = string.Format("Sector #{0}: {1} ({2}°)", sec.Idx + 1, sec.Name, sec.Deg);
            bool prev = _suppressEvents; _suppressEvents = true;
            _slSecB.Value = useWarm ? s.HueWarmB[_activeSector] : s.HueDayB[_activeSector];
            _slSecA.Value = useWarm ? s.HueWarmA[_activeSector] : s.HueDayA[_activeSector];
            _slSecL.Value = Math.Round(_lumaOffsets[_activeSector] * 100.0);
            _suppressEvents = prev;
        }

        private void SetSectorVal(int secIdx, bool isA, sbyte val)
        {
            var s = CurSlot();
            if (_hslTarget == "both" || _hslTarget == "day") { if (isA) s.HueDayA[secIdx] = val; else s.HueDayB[secIdx] = val; }
            if (_hslTarget == "both" || _hslTarget == "warm") { if (isA) s.HueWarmA[secIdx] = val; else s.HueWarmB[secIdx] = val; }
            s.Modified = true;
            _wheel.Invalidate();
            RefreshSlotList();
        }

        private void ApplyHslPreset(string kind)
        {
            PushUndo("12-HSL Preset: " + kind);
            var s = CurSlot();
            int[] dA = new int[12], dB = new int[12];
            // Hardware-calibrated GF1 signs: -B = CCW (Green->Teal), +B = CW (Green->Yellow)
            if (kind == "kodak") { dA[3]=6; dA[4]=10; dA[5]=8; dA[7]=-8; dA[9]=6; dB[3]=-5; dB[4]=-6; dB[5]=5; dB[7]=8; }
            else if (kind == "fuji") { dA[7]=10; dA[8]=14; dA[9]=10; dA[3]=-5; dB[4]=4; dB[6]=-8; dB[7]=-14; dB[8]=-10; dB[9]=6; }
            else if (kind == "classicneg") { dA[3]=10; dA[4]=-6; dA[5]=-10; dA[7]=-10; dA[8]=8; dA[10]=-8; dB[3]=8; dB[4]=6; dB[6]=-12; dB[7]=-18; dB[9]=8; }
            else if (kind == "vivid") { for (int i=0;i<12;i++) dA[i]=14; dB[7]=-6; dB[1]=-5; }
            else if (kind == "muted") { for (int i=0;i<12;i++) dA[i]=-16; }
            for (int i = 0; i < 12; i++)
            {
                s.HueDayA[i] = (sbyte)Gf1Engine.ClampInt(Gf1Engine.StdRef.HueDayA[i] + dA[i], -64, 96);
                s.HueDayB[i] = (sbyte)Gf1Engine.ClampInt(Gf1Engine.StdRef.HueDayB[i] + dB[i], -64, 64);
                s.HueWarmA[i] = (sbyte)Gf1Engine.ClampInt(Gf1Engine.StdRef.HueWarmA[i] + dA[i], -64, 96);
                s.HueWarmB[i] = (sbyte)Gf1Engine.ClampInt(Gf1Engine.StdRef.HueWarmB[i] + dB[i], -64, 64);
            }
            s.Modified = true;
            SyncHslControls();
            RefreshSlotList();
            RenderPreviewAll();
        }

        private void SyncCanisterInputs()
        {
            var s = CurSlot();
            _txtBrand.Text = s.Brand;
            _txtName.Text = s.Name;
            _txtL1.Text = s.Label1;
            _txtL2.Text = s.Label2;
            _cmbCanStyle.SelectedIndex = s.CanisterPal[1] == 7 ? 1 : 0;
        }

        // ---- Rendering ----
        private void LoadSamplePhoto()
        {
            SetPreviewBitmap(Gf1Engine.GenerateSamplePhoto(900, 600));
        }

        private void SetPreviewBitmap(Bitmap bmp)
        {
            int maxD = 1080;
            Bitmap sized = bmp;
            if (bmp.Width > maxD || bmp.Height > maxD)
            {
                double sc = (double)maxD / Math.Max(bmp.Width, bmp.Height);
                sized = new Bitmap(bmp, (int)(bmp.Width * sc), (int)(bmp.Height * sc));
                bmp.Dispose();
            }
            if (_srcBmp != null) _srcBmp.Dispose();
            if (_dstBmp != null) _dstBmp.Dispose();
            _srcBmp = sized;
            _dstBmp = new Bitmap(_srcBmp.Width, _srcBmp.Height, PixelFormat.Format32bppArgb);
            _srcBgra = Gf1Engine.BitmapToBgra(_srcBmp);
            _dstBgra = new byte[_srcBgra.Length];
            _preview.Image = _dstBmp;
            RenderPreviewAll();
        }

        private void RenderPreviewAll()
        {
            if (_srcBgra == null || _slots.Count == 0) return;
            var s = CurSlot();
            double split = _spaceHeld ? 1.0 : _compareMode == "before" ? 1.0 : _compareMode == "after" ? 0.0 : _splitRatio;
            var hist = Gf1Engine.RenderPreview(_srcBgra, _dstBgra, _srcBmp.Width, _srcBmp.Height, s, _warmBlend, split, _lumaOffsets);
            Gf1Engine.BgraToBitmap(_dstBgra, _dstBmp);

            bool showSplit = !_spaceHeld && _compareMode == "split";
            _preview.ShowSplit = showSplit;
            _preview.SplitRatio = _splitRatio;
            _preview.ShowLeftTag = showSplit || split >= 0.99;
            _preview.ShowRightTag = showSplit || split <= 0.01;
            _preview.RightTag = (s.Brand + " " + s.Name).Trim().ToUpperInvariant();
            _preview.Invalidate();

            _hist.Data = hist; _hist.Invalidate();
            _toneGraph.ToneLut256 = Gf1Engine.BuildToneLut256(s); _toneGraph.Invalidate();
            _wheel.Invalidate();
            _hudCan.Look = s; _hudCan.Invalidate();
            _bigCan.Look = s; _bigCan.Invalidate();

            int sum = 0; foreach (int d in s.ToneDeltas) sum += d;
            _lblToneSum.Text = string.Format("SUM {0}/512", sum);
            _lblHudTitle.Text = string.Format("#{0:D2} {1} {2}", _activeIdx + 1, s.Brand, s.Name);
            _lblHudSub.Text = string.Format("{0} | Tone {1}/512 | Day [{2},{3},{4},{5} | {6},{7},{8},{9}]",
                Gf1Engine.IsMono(s) ? "MONOCHROME" : "COLOR", sum,
                s.MatDay[0], s.MatDay[1], s.MatDay[2], s.MatDay[3], s.MatDay[4], s.MatDay[5], s.MatDay[6], s.MatDay[7]);
        }

        // ---- File Dialogs & Import ----
        private void OpenPhotoDialog()
        {
            using (var dlg = new OpenFileDialog { Title = "Open Photo for Live Grading Preview", Filter = "Images (*.jpg;*.jpeg;*.png;*.bmp)|*.jpg;*.jpeg;*.png;*.bmp|All Files|*.*" })
            {
                if (dlg.ShowDialog(this) == DialogResult.OK) LoadPhotoPath(dlg.FileName);
            }
        }

        private void LoadPhotoPath(string path)
        {
            try
            {
                using (var tmp = new Bitmap(path))
                    SetPreviewBitmap(new Bitmap(tmp));
                SetStatus("Loaded photo: " + Path.GetFileName(path));
            }
            catch (Exception ex) { SetStatus("Image error: " + ex.Message, true); }
        }

        private void OpenLooksBinDialog()
        {
            using (var dlg = new OpenFileDialog { Title = "Open Existing GF1LOOKS.BIN", Filter = "GF1 Looks (*.BIN)|*.BIN|All Files|*.*" })
            {
                if (dlg.ShowDialog(this) == DialogResult.OK) LoadLooksBinPath(dlg.FileName);
            }
        }

        private void LoadLooksBinPath(string path)
        {
            try
            {
                _slots = Gf1Engine.ParseLooksBin(File.ReadAllBytes(path));
                _origSlots.Clear();
                foreach (var s in _slots) _origSlots.Add(s.Clone());
                _undo.Clear(); _redo.Clear(); UpdateUndoButtons();
                SelectSlot(0);
                SetStatus("Loaded " + Path.GetFileName(path) + " (" + _slots.Count + " verified looks)");
            }
            catch (Exception ex) { MessageBox.Show(this, ex.Message, "Invalid GF1LOOKS.BIN", MessageBoxButtons.OK, MessageBoxIcon.Error); }
        }

        private void OpenImportDialog()
        {
            using (var dlg = new OpenFileDialog { Title = "Import .CUBE LUT or .XMP Preset", Filter = "LUT / Preset (*.cube;*.xmp)|*.cube;*.xmp|All Files|*.*" })
            {
                if (dlg.ShowDialog(this) == DialogResult.OK) HandleImportPath(dlg.FileName);
            }
        }

        private void HandleImportPath(string path)
        {
            try
            {
                _lastImport = path.EndsWith(".xmp", StringComparison.OrdinalIgnoreCase)
                    ? Gf1Engine.ParseXmpFile(path)
                    : Gf1Engine.ParseCubeFile(path);
                ApplyCurrentImport(true);
            }
            catch (Exception ex)
            {
                _txtImpReport.Text = "IMPORT ERROR:\r\n" + ex.Message;
                SetStatus("Import failed: " + ex.Message, true);
            }
        }

        private void ApplyCurrentImport(bool recordUndo)
        {
            if (_lastImport == null) return;
            if (recordUndo) PushUndo("Import " + _lastImport.Filename);
            double strength = _slImpStr.Value / 100.0;
            var fit = Gf1Engine.FitRgbFnToGf1(_lastImport.EvalRgb, strength);
            var s = CurSlot();
            s.ToneWidths = fit.ToneWidths; s.ToneDeltas = fit.ToneDeltas;
            s.MatDay = fit.MatDay; s.MatWarm = fit.MatWarm;
            s.HueDayA = fit.HueDayA; s.HueDayB = fit.HueDayB;
            s.HueWarmA = fit.HueWarmA; s.HueWarmB = fit.HueWarmB;
            s.Modified = true;

            if (_chkImpRename.Checked)
            {
                string title = (_lastImport.Title ?? "Imported Look").Replace('_', ' ').Replace('-', ' ').Trim();
                if (title.Length > 31) title = title.Substring(0, 31);
                s.Brand = _lastImport.Filename.EndsWith(".xmp", StringComparison.OrdinalIgnoreCase) ? "XMP Look" : "LUT Film";
                s.Name = title;
                var w = title.ToUpperInvariant().Split(new[] { ' ' }, StringSplitOptions.RemoveEmptyEntries);
                s.Label1 = w.Length > 0 ? w[0].Substring(0, Math.Min(6, w[0].Length)) : "LUT";
                s.Label2 = w.Length > 1 ? w[1].Substring(0, Math.Min(6, w[1].Length)) : "";
            }
            _txtImpReport.Text = string.Format(
                "Source   : {0}\r\nFormat   : {1}\r\nStrength : {2}%\r\nMode     : {3}\r\nGF1 Fit  : {4}% hardware match (RMS {5:0.00}%)\r\nDay Mat  : [{6},{7},{8},{9} | {10},{11},{12},{13}]\r\nMapped   : 70B Tone Curve + Day/Warm Matrix + 12-Sector Hue/Chroma\r\n\r\nSwitch to Tone / Colour / 12-HSL tabs to fine-tune!",
                _lastImport.Filename, _lastImport.Kind, (int)Math.Round(strength * 100),
                fit.IsMono ? "Monochrome (B&W)" : "Color", fit.MatchPct, fit.Rms * 100.0,
                fit.MatDay[0], fit.MatDay[1], fit.MatDay[2], fit.MatDay[3], fit.MatDay[4], fit.MatDay[5], fit.MatDay[6], fit.MatDay[7]);
            SelectSlot(_activeIdx);
            SetStatus(string.Format("Imported {0} -> Slot #{1} ({2}% GF1 match)", _lastImport.Filename, _activeIdx + 1, fit.MatchPct));
        }

        private void ExportLooksBinDialog()
        {
            using (var dlg = new SaveFileDialog { Title = "Export GF1LOOKS.BIN to SD Card", Filter = "GF1 Film Looks (*.BIN)|*.BIN", FileName = "GF1LOOKS.BIN" })
            {
                if (dlg.ShowDialog(this) == DialogResult.OK)
                {
                    uint crc, fnv;
                    byte[] bytes = Gf1Engine.PackLooksBin(_slots, out crc, out fnv);
                    File.WriteAllBytes(dlg.FileName, bytes);
                    SetStatus(string.Format("Exported {0} ({1:N0} B, CRC32={2:X8}, FNV1a={3:X8})", Path.GetFileName(dlg.FileName), bytes.Length, crc, fnv));
                }
            }
        }

        private void SavePreviewDialog()
        {
            if (_dstBmp == null) return;
            using (var dlg = new SaveFileDialog { Title = "Save Graded Preview JPG", Filter = "JPEG Image (*.jpg)|*.jpg", FileName = "GF1_" + CurSlot().Name.Replace(' ', '_') + ".jpg" })
            {
                if (dlg.ShowDialog(this) == DialogResult.OK)
                {
                    _dstBmp.Save(dlg.FileName, ImageFormat.Jpeg);
                    SetStatus("Saved preview -> " + Path.GetFileName(dlg.FileName));
                }
            }
        }

        // ---- Keyboard Shortcuts & Drag-Drop ----
        protected override bool ProcessCmdKey(ref Message msg, Keys keyData)
        {
            bool inText = ActiveControl is TextBox || ActiveControl is NumericUpDown;
            if (!inText)
            {
                if (keyData == (Keys.Control | Keys.Z)) { PerformUndo(); return true; }
                if (keyData == (Keys.Control | Keys.Y) || keyData == (Keys.Control | Keys.Shift | Keys.Z)) { PerformRedo(); return true; }
            }
            return base.ProcessCmdKey(ref msg, keyData);
        }

        protected override void OnKeyDown(KeyEventArgs e)
        {
            base.OnKeyDown(e);
            if (e.KeyCode == Keys.Space && !(ActiveControl is TextBox) && !(ActiveControl is NumericUpDown))
            {
                e.Handled = true; e.SuppressKeyPress = true;
                if (!_spaceHeld) { _spaceHeld = true; RenderPreviewAll(); }
            }
        }

        protected override void OnKeyUp(KeyEventArgs e)
        {
            base.OnKeyUp(e);
            if (e.KeyCode == Keys.Space && _spaceHeld) { _spaceHeld = false; RenderPreviewAll(); }
        }

        protected override void OnDragEnter(DragEventArgs drgevent)
        {
            base.OnDragEnter(drgevent);
            if (drgevent.Data.GetDataPresent(DataFormats.FileDrop)) drgevent.Effect = DragDropEffects.Copy;
        }

        protected override void OnDragDrop(DragEventArgs drgevent)
        {
            base.OnDragDrop(drgevent);
            var files = drgevent.Data.GetData(DataFormats.FileDrop) as string[];
            if (files == null || files.Length == 0) return;
            string p = files[0], lo = p.ToLowerInvariant();
            if (lo.EndsWith(".cube") || lo.EndsWith(".xmp")) { SwitchTab(3); HandleImportPath(p); }
            else if (lo.EndsWith(".bin")) LoadLooksBinPath(p);
            else LoadPhotoPath(p);
        }

        [STAThread]
        static void Main(string[] args)
        {
            if (args.Length > 0 && args[0] == "--selftest")
            {
                var refB = LoadEmbeddedGz("gf1_ref.json.gz");
                if (refB != null) Gf1Engine.LoadStdRefJson(Encoding.UTF8.GetString(refB));
                var lkB = LoadEmbeddedGz("default_looks.bin.gz");
                List<Gf1Look> slots;
                uint crc, fnv;
                byte[] repack;
                if (lkB != null)
                {
                    slots = Gf1Engine.ParseLooksBin(lkB);
                    repack = Gf1Engine.PackLooksBin(slots, out crc, out fnv);
                    if (repack.Length != lkB.Length) throw new Exception("Length mismatch");
                    for (int i = 0; i < lkB.Length; i++) if (repack[i] != lkB[i]) throw new Exception("Byte mismatch at " + i);
                }
                else
                {
                    slots = new List<Gf1Look>();
                    for (int i = 0; i < Gf1Engine.MAX_SLOTS; i++)
                        slots.Add(Gf1Engine.MakeNeutralLook(i, "GF1 Lab", "Film Roll " + (i + 1), "FILM", (i + 1).ToString()));
                    repack = Gf1Engine.PackLooksBin(slots, out crc, out fnv);
                    var parsed = Gf1Engine.ParseLooksBin(repack);
                    if (parsed.Count != Gf1Engine.MAX_SLOTS) throw new Exception("Neutral roundtrip mismatch");
                }
                using (var bmp = Gf1Engine.GenerateSamplePhoto(320, 200))
                {
                    var src = Gf1Engine.BitmapToBgra(bmp);
                    var dst = new byte[src.Length];
                    Gf1Engine.RenderPreview(src, dst, bmp.Width, bmp.Height, slots[0], 0.0, 0.5, null);
                }
                Console.WriteLine("NATIVE_SELFTEST_OK embedded={0} slots={1} bytes={2} crc32={3:X8} fnv1a={4:X8}",
                    lkB != null ? "yes" : "no", slots.Count, repack.Length, crc, fnv);
                return;
            }
            Application.EnableVisualStyles();
            Application.SetCompatibleTextRenderingDefault(false);
            Application.Run(new MainForm());
        }
    }
}
