#!/bin/sh
# Byte order tests: the same code and expected values as a little-endian and as a
# 32-bit big-endian PowerPC program. Linux or WSL; needs gcc, powerpc-linux-gnu-gcc
# and qemu-ppc (Debian: gcc-powerpc-linux-gnu qemu-user), and gcc -m32 (gcc-multilib).
cd "$(dirname "$0")/../../.." || exit 1
out=$(mktemp -d) || exit 1
trap 'rm -rf "$out"' EXIT
psyz=third_party/psyz
# Padding is copied into packets, so uninitialised bytes are made the same everywhere.
flags="-ftrivial-auto-var-init=zero -O1 -g -w -std=gnu11 -fno-strict-aliasing -fno-pie -ffunction-sections -fdata-sections -D__psyz"
psyz_flags="$flags -I$psyz/psyz/include"
game_flags="$flags -Iinclude -Iplatform/wii/include -I$psyz/psyz/include
    -Ithird_party/libchdr/include -Isrc/overlays/fx_common -Isrc/main/fieldfx -Isrc/overlays/room_lib
    -Isrc/overlays/room_m273_liberty"
psyz_sources="platform/wii/tests/psyz_test.c $psyz/psyz/src/psyz/libgpu.c
    $psyz/psyz/src/psyz/libgte.c $psyz/psyz/src/psyz/libgte_sw_sqrt.c
    $psyz/psyz/src/psyz/libpress.c $psyz/decomp/src/libpress/libpress.c $psyz/decomp/src/libgpu/prim.c $psyz/decomp/src/libgpu/sys.c $psyz/decomp/src/libgte/geo_03.c
    $psyz/decomp/src/libgte/msc02.c $psyz/decomp/src/libgte/sqrtbl.c $psyz/decomp/src/libgte/ratan.c"
game_sources="platform/wii/tests/game_test.c src/main/draw/color_quad.c src/main/draw/wipe.c
    src/main/draw/text.c src/main/asset/game_state.c
    src/main/text/tables.c src/overlays/fx_common/effects.c src/overlays/fx_common/effect_init.c
    platform/wii/tests/gte_test.c platform/wii/tests/effects_test.c src/main/psyq/libgte/mtx_000.c
    src/main/psyq/libgte/mtx_001.c src/main/psyq/libgte/mtx_004.c src/main/psyq/libgte/mtx_06.c
    src/main/psyq/libgte/msc06.c src/main/render/object.c src/main/fieldfx/geometry.c
    src/main/fieldfx/sprite_render.c src/main/fieldfx/collision.c
    platform/wii/tests/position_test.c src/main/render/camera.c src/main/field/actor_collision.c
    src/main/fieldfx/task_list.c src/main/fieldfx/object_script.c
    platform/wii/tests/battle_test.c src/main/battle/setup.c src/main/battle/commands.c
    src/main/battle/context.c src/main/aya/stats.c src/main/menu/save_slot.c
    platform/wii/tests/room_test.c src/main/scene/archive_order.c src/main/cdrom/scene_assets.c
    src/main/script/node_pool.c src/main/render/mesh_entry.c src/main/render/mesh_list.c src/main/math/fixed_mul.c
    platform/wii/tests/model_test.c src/main/fieldfx/model.c src/main/render/wireframe.c
    src/main/anim/bone_rotations.c src/overlays/fx_common/model_buffers.c src/overlays/fx_common/camera.c
    src/main/pm/disc_tables.c
    platform/wii/tests/save_test.c src/main/memcard/save_flow.c src/main/battle/encounter.c platform/wii/tests/resident_test.c    platform/wii/tests/picture_test.c src/main/scene/player_movement.c src/main/menu/status_panels.c
    src/main/draw/text_render.c src/overlays/boot_display/image_display.c src/overlays/boot_display/text_screen.c
    src/overlays/menu_memcard/image_nodes.c src/overlays/menu_memcard/video_playback.c
    src/overlays/mdec_diag/vlc_build.c src/overlays/mdec_diag/vlc_c.c"
# The tests have their own disc and sound calls in place of these from scene_assets.c.
extra_scene_assets=
for name in Asset_Find08w CdRom_BindImage CdRom_PollReady \
    CdRom_ReadSectors CdRom_ReadSectorsFromLba g_CdImage pe_disc_find pe_disc_read pe_disc_read_raw; do
    extra_scene_assets="$extra_scene_assets -D$name=${name}_unused"
done

build() { # compiler, output
    dir=$out/$2; mkdir "$dir"
    for f in $psyz_sources; do echo "$psyz_flags -c $f -o $dir/psyz_$(basename "$(dirname "$f")")_$(basename "$f" .c).o"; done > "$dir/jobs"
    for f in $game_sources; do
        extra=; case $f in */scene_assets.c) extra=$extra_scene_assets;; esac
        echo $game_flags $extra -c "$f" -o "$dir/$(basename "$(dirname "$f")")_$(basename "$f" .c).o"
    done >> "$dir/jobs"
    xargs -P 2 -L 1 "$1" < "$dir/jobs" &&
        # Only the functions the tests reach are kept. What those refer to must exist.
        "$1" -static -no-pie -Wl,--gc-sections "$dir"/*.o -o "$out/$2.test" -lm
}
# The sound driver with the software SPU, a program of its own.
build_sound() { # output, compiler and its options
    dir=$out/$1; output=$1; shift; mkdir "$dir"
    for f in $(grep -o 'decomp/src/libspu/[a-z0-9_]*\.c' $psyz/psyz/CMakeLists.txt) psyz/src/psyz/libspu.c psyz/src/psyz/psyz_spu.c psyz/src/wii/wii_audio.c; do
        echo "$psyz_flags -c $psyz/$f -o $dir/psyz_$(basename "$(dirname "$f")")_$(basename "$f" .c).o"; done > "$dir/jobs"
    for f in platform/wii/tests/sound_test.c src/main/akao/*.c src/main/psyq/libspu/s_svva.c; do
        echo $game_flags -c "$f" -o "$dir/$(basename "$f" .c).o"; done >> "$dir/jobs"
    xargs -P 2 -L 1 "$@" < "$dir/jobs" &&
        "$@" -static -no-pie -Wl,--gc-sections "$dir"/*.o -o "$out/$output.test" -lm
}
# The renderer: against PsyZ's reference renderer, then the same pictures big-endian.
raster="$psyz_flags platform/wii/tests/raster_test.c $psyz/psyz/src/wii/wii_raster.c"
status=0
build gcc little & little=$!
build powerpc-linux-gnu-gcc big & big=$!
gcc $raster -O2 -DREFERENCE -Iplatform/wii/include platform/wii/tests/raster_reference.c -static -no-pie -o "$out/raster" -lm && "$out/raster" || status=1
powerpc-linux-gnu-gcc $raster -O2 -static -no-pie -o "$out/raster_big" && qemu-ppc "$out/raster_big" || status=1
wait $little && "$out/little.test" || status=1
wait $big && qemu-ppc "$out/big.test" || status=1
build_sound sound_little gcc -m32 & little=$!
build_sound sound_big powerpc-linux-gnu-gcc & big=$!
wait $little && "$out/sound_little.test" || status=1
wait $big && qemu-ppc "$out/sound_big.test" || status=1
exit $status
