#!/bin/sh
# What a terminal shows for the pictures of tests/redronin/term-host.sh: a
# prompt, a listing, a diff, a log, the sixteen colours, and Japanese.
# term-demo.sh [NAME]: NAME is the window's title.
printf '\033]2;%s\007' "${1:-ronin@study: ~/Projects/desk}"
e() { printf '\033[%sm' "$1"; }
p() { e '38;5;1'; printf 'ronin'; e 0; e '38;5;8'; printf '@'; e 0; e '38;5;3'; printf 'study'; e 0
	printf ' '; e '38;5;4;1'; printf '~/Projects/desk'; e 0; e '38;5;8'; printf ' (rr/term)'; e 0
	printf ' \033[1m$\033[0m %s\n' "$1"; }
p 'ls -l src'
printf 'drwxr-xr-x  '; e '38;5;4;1'; printf 'art'; e 0; printf '        '; e '38;5;2;1'; printf 'build.sh'; e 0
printf '      thing-terminal.c   '; e '38;5;6'; printf 'term.h -> ../include/term.h'; e 0; printf '\n'
p 'git diff --stat'
printf ' src/term.c           | 512 '; e 32; printf '++++++++++++++'; e 0; printf '\n'
printf ' src/thing-terminal.c | 230 '; e 32; printf '+++++++'; e 31; printf -- '--'; e 0; printf '\n'
printf ' '; e 36; printf '@@ -12,7 +12,9 @@'; e 0; printf ' static void tb_paint(cairo_t *cr)\n'
e 31; printf -- '-\tcairo_set_source_rgb(cr, 0.30, 0.18, 0.09);'; e 0; printf '\n'
e 32; printf '+\trgb(cr, shade(t->lacquer, t->paper, 0.07), 1.0);'; e 0; printf '\n'
p 'journalctl -n 3'
e 90; printf 'Nov 28 16:40'; e 0; printf ' desk: '; e 33; printf 'warning:'; e 0; printf ' the room traced again in hinoki\n'
e 90; printf 'Nov 28 16:41'; e 0; printf ' desk: '; e '31;1'; printf 'error:'; e 0; printf ' no seal for the sheet\n'
e 90; printf 'Nov 28 16:41'; e 0; printf ' desk: '; e 35; printf 'note:'; e 0; printf ' 浪人の夜から道場の朝へ — 端末も同じ色に\n'
p 'colours'
for i in 0 1 2 3 4 5 6 7; do e "48;5;$i"; printf '  %2d  ' "$i"; e 0; done; printf '\n'
for i in 8 9 10 11 12 13 14 15; do e "48;5;$i"; printf '  %2d  ' "$i"; e 0; done; printf '\n'
for i in 0 1 2 3 4 5 6 7; do e "38;5;$i"; printf ' text%d' "$i"; e 0; done; printf '\n'
for i in 8 9 10 11 12 13 14 15; do e "38;5;$i;1"; printf ' bold%d' "$i"; e 0; done; printf '\n'
printf 'https://example.org/desk/terminal  '; e 4; printf 'underlined'; e 0; printf '  '; e 7; printf ' reversed '; e 0; printf '\n'
p ''
exec sleep 100000
