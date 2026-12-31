# dev.6.1 diagnostic visibility fix (2027-01-01)
User reports normal Live View with no diagnostic, but the Film Hook menu opens.
This does not alone prove which SD binary is loaded. There is a concrete static
bug: GF1 v1.22 plane-0 getter at 0x7BC4723F can return 0x1064D000 and
0x106CB900 (instruction sites 0x7BC472A0 and 0x7BC472BD). Upstream's
get_uncached_fb masks and ORs those into 0xB464D000 and 0xB46CB900.
The dev.6 guard instead rejected these raw addresses. dev.6.1 permits only
these two additional low values, retaining size/stride/address bounds checks.
No blanket low-memory aliasing, new hook, flash patch or exposure write.

To discriminate wrong SD binary from display guard: choose NO FILM in the
ordinary Film Hook UI. Its title should now include D61 DIAG (instead of STOCK
COLOR). A 9-line panel should appear above the menu if geometry matches, and
in ordinary Live View after closing the menu. First line D61 S / A / FB reports
UI state, app mode, raw framebuffer pointer and the read status. MATCH means
two matching reads, CHANGING means samples differed (the second sample is for
observation only), READ FAIL means no complete sample. These are not verified
meter freshness or exposure units. No data is used to control exposure.
The strict capture API still rejects unequal samples.

If D61 DIAG is visible but there is no panel, report a clear screen photo
with the menu open and one after closing; no flash needed. Check stock mode
with a power cycle, not while the SD file is being read/written. If uncertain,
replace the original 1.0.1 runtime. Film Hook SD runtime is still experimental.
