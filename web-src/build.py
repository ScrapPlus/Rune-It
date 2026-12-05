#!/usr/bin/env python3
"""Builds the Magelight UI page and the preview page from one source (core.css + core.js + stage.html)."""
import pathlib

W = pathlib.Path(__file__).resolve().parent
R = W.parent


def rd(name):
    return (W / name).read_text(encoding='utf-8')


css, js, stage = rd('core.css'), rd('core.js'), rd('stage.html')
assert '</script' not in js

mod = (rd('mod_shell.html')
       .replace('{{CSS}}', css)
       .replace('{{STAGE}}', stage.replace('{{ROOT_CLASS}}', 'rf-root'))
       .replace('{{JS}}', js))
mod_out = R / 'package/Magelight/RuneIt/views/game/index.html'
mod_out.parent.mkdir(parents=True, exist_ok=True)
mod_out.write_text(mod, encoding='utf-8')

prev = (rd('preview_shell.html')
        .replace('{{CORE_CSS}}', css)
        .replace('{{PREVIEW_CSS}}', rd('preview.css'))
        .replace('{{STAGE}}', stage.replace('{{ROOT_CLASS}}', 'rf-root rf-preview'))
        .replace('{{CORE_JS}}', js)
        .replace('{{PREVIEW_JS}}', rd('preview.js')))
prev_out = R / 'preview/RuneIt_Preview.html'
prev_out.parent.mkdir(parents=True, exist_ok=True)
prev_out.write_text(prev, encoding='utf-8')
print('mod    ', mod_out, len(mod), 'bytes')
print('preview', prev_out, len(prev), 'bytes')
