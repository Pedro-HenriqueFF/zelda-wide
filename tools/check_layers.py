#!/usr/bin/env python3
"""Checks that the source folders only include what the layering allows (run by tools/check.sh).
   util  - nothing            core   - util            game  - util
   shadow - core, game, util  wide   - core, game, shadow, util   app - everything
A file may always include its own folder. Prints every violation; exit code 1 if there is one."""
import glob, os, re, sys
root = sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.path.dirname(os.path.abspath(__file__)), '..')
ALLOWED = {'util': set(), 'core': {'util'}, 'game': {'util'}, 'shadow': {'core', 'game', 'util'},
           'wide': {'core', 'game', 'shadow', 'util'}, 'app': {'core', 'game', 'shadow', 'wide', 'util'}}
bad = 0
for path in sorted(glob.glob(os.path.join(root, 'src', '*', '*'))):
    if not path.endswith(('.cpp', '.h')): continue
    folder = os.path.basename(os.path.dirname(path))
    if folder not in ALLOWED: print('unknown source folder: src/%s' % folder); bad += 1; continue
    for n, line in enumerate(open(path, encoding='utf-8', errors='replace'), 1):
        m = re.match(r'\s*#include\s+"([a-z]+)/[^"]+"', line)
        if m and m.group(1) != folder and m.group(1) not in ALLOWED[folder]:
            print('%s:%d: src/%s must not include %s/ (%s)' % (os.path.relpath(path, root), n, folder, m.group(1), line.strip())); bad += 1
if bad: print('layering: %d violation(s)' % bad); sys.exit(1)
print('layers OK')
