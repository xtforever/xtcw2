# Vendored MLS

Source: `~/git/mls`, branch `xtcw2-compat`
Base commit: `2f0bc6b` (upstream `main`) + XTCW compatibility commit `742d201`

The tree contains the upstream `lib/` sources, the generated single-header
amalgamation `mls_full.h`, and `generate_amalgam.py`.  XTCW builds
`utils/mls.c` as one translation unit from `mls_full.h`
(`MLS_FULL_IMPLEMENTATION`).

To refresh after an upstream change:

```sh
cd ~/git/mls
python3 generate_amalgam.py
cd /home/jens/git/xtcw2-x1
cp -p ~/git/mls/mls_full.h third_party/mls/
cp -p ~/git/mls/generate_amalgam.py third_party/mls/
find ~/git/mls/lib -maxdepth 1 -type f \( -name '*.c' -o -name '*.h' \) \
    -exec cp -p {} third_party/mls/lib/ \;
```

Local XTCW compatibility additions (commit `742d201`):

- `lib/m_legacy.[ch]`: historic `v_*`, `se_*`, `escape_*`, `mstrcmp`,
  `mstr_to_long`, `s_empty`, `VAR_NAME`, `v_create`.
- `lib/m_tool.c`: completed the public `m_tool.h` API (`m_free_user`,
  `m_free_list`, `m_map`, `glob_match`, `s_regex`, ...).
- `lib/mls_ext.c`: `conststr_find_c`, `conststr_stats`, conststr reset in
  `m_destruct`, and separate `freed` tracking for debug owners so a negative
  line number never overwrites a recorded debug line.
- `lib/mls_ext.h`: `m_debug_owner_line` / `m_debug_owner_freed` introspection.
