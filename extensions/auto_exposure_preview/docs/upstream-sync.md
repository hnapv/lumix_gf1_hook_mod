# Keeping the extension up to date
Fork the original MIT repository into the user's account. Do not modify the
original owner's repository or an unrelated project.

Recommended layout in the fork:
- `main`: original fork branch (not edited by this extension).
- `auto-exposure-preview`: development branch based on upstream main.
- `extensions/auto_exposure_preview/`: this module + its tests, isolated from
  the original source. The future GF1 adapter/Makefile integration should be
  small, reviewed commits separate from the portable module.

Example once the fork exists (replace OWN_REPO with the actual fork URL):
```sh
git clone OWN_REPO
cd lumix_gf1_hook_mod
git remote add upstream https://github.com/huubinh-git/lumix_gf1_hook_mod.git
git fetch upstream
git switch -c auto-exposure-preview upstream/main
# Copy this package into extensions/auto_exposure_preview/; commit only source.
git add extensions/auto_exposure_preview
git commit -m "Add auto exposure preview policy and firmware inspection"
git push -u origin auto-exposure-preview
```

To update after the original author publishes a new version:
```sh
git fetch upstream --tags
git switch auto-exposure-preview
git merge v1.0.1  # or the next specifically reviewed upstream release tag
make -C extensions/auto_exposure_preview test
```
Check the new upstream loader ABI, RAM layout, hook addresses and payload format.
Resolve conflicts manually. Repeat camera-hardware acceptance tests and regenerate
the native payload before tagging a new release; never auto-publish flash firmware
just because a merge compiles. Preserve any previously working user's SD-runtime
file and restoration firmware outside the repository. Never commit Panasonic's
proprietary stock firmware or generated full firmware images.

For each new tag, audit every source anchor in tools/prepare_diag.py and add a
separate exact profile; never disable the hash checks to make a new version
compile. Keep the upstream release payload and GF1LOOKS.BIN intact. Build and
verify the SD runtime only with its matching loader and recipes.
