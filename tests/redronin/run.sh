#!/bin/sh
# Build this tree in the Docker build image (desk:dev), install it into a
# copy of the runtime image (desk:baseline, from the Dockerfile at the top)
# and run headless.sh there (or layershell.sh: run.sh layershell). Pictures
# and logs land in out/redronin. The film and GLES checks the image cannot
# make are tests/redronin/film-host.sh's, on the host.
#   docker build --target build -t desk:dev . && docker build -t desk:baseline .
set -eu
root="$(cd "$(dirname "$0")/../.." && pwd)"
mkdir -p "$root/out/redronin" "$root/out/cache"
rm -rf "$root/out/destdir"
docker run --rm -u "$(id -u):$(id -g)" -v "$root:/work" -w /work desk:dev sh -c '
	[ -d build-docker ] || meson setup build-docker --buildtype=debugoptimized
	meson configure build-docker -Dprefix=/usr -Dsysconfdir=/etc
	meson compile -C build-docker && meson test -C build-docker --print-errorlogs \
		&& DESTDIR=/work/out/destdir meson install -C build-docker --quiet'
# the runtime image with ffmpeg, so a film can be made and looked at
# (film-clean.sh): a small image of its own on desk:baseline, made once; if
# it cannot be made (no network), the suite runs without the film check
img=desk:baseline-film
if ! docker image inspect "$img" >/dev/null 2>&1; then
	printf 'FROM desk:baseline\nRUN apt-get update && apt-get install -y --no-install-recommends ffmpeg && rm -rf /var/lib/apt/lists/*\n' \
		| docker build -q -t "$img" - >/dev/null || img=desk:baseline
fi
docker run --rm -v "$root:/work" -v "$root/out/redronin:/out" \
	-v "$root/out/cache:/tmp/desk-cache" "$img" \
	sh -c 'cp -a /work/out/destdir/usr/. /usr/ && cp /work/scripts/desk-ctl /usr/bin/desk-ctl \
		&& chmod +x /usr/bin/desk-ctl && sh /work/tests/redronin/'"${1:-headless}"'.sh'
