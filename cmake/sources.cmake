set(GAME_SOURCES
    bg_boatmove.cpp bg_enginekinds.cpp bg_groundmove.cpp bg_helomove.cpp bg_hovermove.cpp bg_loadouts.cpp bg_lqmmove.cpp bg_md3util.cpp
    bg_mfq3util.cpp bg_missileflight.cpp bg_missionrules.cpp bg_misc.cpp bg_planemove.cpp bg_pmove.cpp bg_rocketstrike.cpp bg_slidemove.cpp bg_vehicledata.cpp
    vehicles/boats/pbr31mk2.cpp vehicles/ground/bmp-3.cpp vehicles/ground/brdm2.cpp vehicles/ground/fav.cpp vehicles/ground/humvee_50cal.cpp vehicles/ground/humvee_avng.cpp vehicles/ground/m1.cpp
    vehicles/ground/m4.cpp vehicles/ground/mlrs.cpp vehicles/ground/panzeriii.cpp vehicles/ground/t-90.cpp vehicles/ground/zsu-23.cpp vehicles/helos/comanche.cpp
    vehicles/helos/helo.cpp vehicles/helos/mi-24.cpp vehicles/helos/mi-35.cpp vehicles/helos/uh-1.cpp vehicles/infantry/lqm_woman.cpp vehicles/infantry/lqm_man.cpp
    vehicles/planes/a10.cpp vehicles/planes/b-2.cpp vehicles/planes/b17g.cpp vehicles/planes/bf-109g.cpp vehicles/planes/camel.cpp vehicles/planes/dr1.cpp
    vehicles/planes/f-105.cpp vehicles/planes/f-14.cpp vehicles/planes/f-15.cpp vehicles/planes/f-16.cpp vehicles/planes/f-18.cpp vehicles/planes/f-22.cpp vehicles/planes/f-5.cpp vehicles/planes/fw190a8.cpp vehicles/planes/gr7.cpp
    vehicles/planes/jas-39.cpp vehicles/planes/p-51d.cpp vehicles/planes/spitfire_mk5b.cpp vehicles/planes/su-27.cpp vehicles/planes/yf-23.cpp vehicles/registry.cpp
    bg_weapondata.cpp g_active.cpp g_arenas.cpp g_boat.cpp g_client.cpp g_cmds.cpp
    g_combat.cpp g_entity.cpp g_groundinstallation.cpp g_groundvehicle.cpp g_helo.cpp g_items.cpp
    g_level.cpp g_lqm.cpp g_main.cpp g_mem.cpp g_mfq3ents.cpp g_mfq3util.cpp g_misc.cpp
    g_basedefence.cpp g_miscvehicle.cpp g_missile.cpp g_missileguidance.cpp g_missionrules.cpp g_missions.cpp g_mover.cpp g_plane.cpp g_scripts.cpp g_session.cpp
    g_spawn.cpp g_svcmds.cpp g_target.cpp g_team.cpp g_trigger.cpp g_utils.cpp g_vehicle.cpp
    g_waypoint.cpp g_weapon.cpp g_world.cpp game.cpp mf_client.cpp mf_vehiclespawn.cpp)
list(APPEND GAME_SOURCES
    bots/core/manager.cpp bots/core/characters.cpp bots/core/debug.cpp bots/core/lod.cpp bots/core/telemetry.cpp
    bots/goals/goals.cpp bots/goals/capabilities.cpp
    bots/senses/senses.cpp
    bots/world/world.cpp bots/world/threat.cpp bots/world/query.cpp bots/world/hints.cpp
    bots/navigation/airnav.cpp bots/navigation/groundnav.cpp bots/navigation/intercept.cpp bots/navigation/danger.cpp
    bots/control/helo.cpp
    bots/crew/gunner.cpp bots/crew/engine.cpp bots/crew/countermeasures.cpp bots/crew/weaponbay.cpp
    bots/weapons/weapons.cpp bots/weapons/envelope.cpp bots/weapons/rocketaim.cpp
    bots/team/team.cpp bots/team/orders.cpp
    bots/pilots/plane/tree.cpp bots/pilots/plane/takeoff.cpp bots/pilots/plane/combat.cpp bots/pilots/plane/bombing.cpp
    bots/pilots/plane/patrol.cpp bots/pilots/plane/flight.cpp bots/pilots/plane/safety.cpp bots/pilots/plane/landing.cpp
    bots/pilots/helo/tree.cpp bots/pilots/helo/rearm.cpp bots/pilots/helo/transport.cpp bots/pilots/helo/combat.cpp
    bots/pilots/helo/stealth.cpp bots/pilots/helo/patrol.cpp bots/pilots/helo/flight.cpp
    bots/pilots/surface/tree.cpp bots/pilots/surface/cover.cpp bots/pilots/surface/combat.cpp bots/pilots/surface/support.cpp bots/pilots/surface/drive.cpp
    bots/pilots/infantry/tree.cpp bots/pilots/infantry/boarding.cpp bots/pilots/infantry/walking.cpp bots/pilots/infantry/rider.cpp)
list(TRANSFORM GAME_SOURCES PREPEND "${SOURCE_DIR}/game/")

set(CGAME_SOURCES
    cg.cpp cg_airborne.cpp cg_announcer.cpp cg_bombfire.cpp cg_grounddrift.cpp cg_spells.cpp vehicles/boat.cpp vehicles/ground.cpp vehicles/helo.cpp vehicles/infantry.cpp vehicles/infantry_pose.cpp vehicles/installation.cpp vehicles/plane.cpp vehicles/shared.cpp vehicles/unmanned.cpp cg_burner.cpp cg_burning.cpp cg_casings.cpp cg_gibs.cpp cg_cockpit.cpp cg_consolecmds.cpp cg_damagesmoke.cpp cg_devsound.cpp cg_draw.cpp cg_drawnewhud.cpp
    cg_drawtools.cpp cg_dustcolour.cpp cg_effects.cpp cg_enginesound.cpp cg_ents.cpp cg_event.cpp cg_exhaust.cpp cg_groundcover.cpp cg_heatshimmer.cpp cg_gunblast.cpp cg_hullsway.cpp cg_impacts.cpp cg_info.cpp
    cg_localents.cpp cg_main.cpp cg_mapentities.cpp cg_marks.cpp cg_mission.cpp cg_missionedit.cpp cg_missioneditor.cpp cg_missiletrails.cpp cg_modelshape.cpp cg_trackmarks.cpp
    cg_particles.cpp cg_pickups.cpp cg_players.cpp cg_playerstate.cpp cg_predict.cpp cg_puffs.cpp cg_ricochets.cpp cg_rocketblast.cpp cg_rotordust.cpp cg_runwaylights.cpp cg_scoreboard.cpp
    cg_servercmds.cpp cg_skycolumns.cpp cg_smokeveil.cpp cg_snapshot.cpp cg_struck.cpp cg_testmodel.cpp cg_util.cpp cg_vehiclefx.cpp cg_wakes.cpp cg_watersurface.cpp cg_waterspray.cpp cg_weather.cpp cg_wingtips.cpp
    cg_view.cpp cg_weapons.cpp cg_wind.cpp cg_winglights.cpp cg_wrecks.cpp ui_displaycontext_cg.cpp ui_utils_cg.cpp)
list(TRANSFORM CGAME_SOURCES PREPEND "${SOURCE_DIR}/cgame/")

set(UI_SOURCES
    ui.cpp ui_atoms.cpp ui_commanddef.cpp ui_controls.cpp ui_displaycontext.cpp
    ui_displaycontext_ui.cpp ui_gameinfo.cpp ui_hashutils.cpp ui_itemcapture.cpp
    ui_keywordhash.cpp ui_main.cpp ui_missions.cpp ui_memtools.cpp ui_precomp.cpp ui_util.cpp ui_utils.cpp
    ui_utils_ui.cpp ui_layout.cpp ui_lists.cpp ui_screens.cpp ui_widgets.cpp
    ui_backdrop.cpp ui_backdrop_canvas.cpp ui_backdrop_data.cpp ui_backdrop_fire.cpp ui_backdrop_gun.cpp ui_backdrop_layers.cpp ui_backdrop_paths.cpp ui_backdrop_vehicles.cpp)
list(TRANSFORM UI_SOURCES PREPEND "${SOURCE_DIR}/ui/")

set(RENDERER_COMMON_SOURCES
    tr_font.cpp tr_image_bmp.cpp tr_image_jpg.cpp tr_image_pcx.cpp tr_image_png.cpp
    tr_image_pvr.cpp tr_image_tga.cpp tr_image_dds.cpp tr_image_late.cpp tr_image_colour.cpp tr_noise.cpp tr_detail.cpp tr_image_file.cpp
    tr_maplight.cpp)
list(TRANSFORM RENDERER_COMMON_SOURCES PREPEND "${SOURCE_DIR}/renderercommon/")

set(QCOMMON_SOURCES
    qcommon/background_reads.cpp qcommon/saved_files.cpp qcommon/cm_load.cpp qcommon/cm_patch.cpp qcommon/cm_polylib.cpp qcommon/cm_test.cpp
    qcommon/cm_trace.cpp qcommon/cmd.cpp qcommon/common.cpp qcommon/cvar.cpp qcommon/files.cpp
    qcommon/huffman.cpp qcommon/jobs.cpp qcommon/json.cpp qcommon/md4.cpp qcommon/md5.cpp qcommon/msg.cpp qcommon/net_chan.cpp qcommon/pack_key.cpp qcommon/pack_open.cpp qcommon/release_assets.cpp qcommon/sealed_pack.cpp qcommon/unzip.cpp
    game/q_math.cpp game/q_shared.cpp)
list(TRANSFORM QCOMMON_SOURCES PREPEND "${SOURCE_DIR}/")

# support for encrypted pk3s. Without MF_PACK_KEY the build only reads plain pk3s
set(MF_PACK_KEY "$ENV{MF_PACK_KEY}" CACHE FILEPATH "Key file for encrypted pk3s, empty reads plain pk3s only")
set(MF_GENERATED_DIR "${CMAKE_BINARY_DIR}/generated")
set(MF_PACK_KEY_HEADER "${MF_GENERATED_DIR}/pack_key_data.h")
set(MF_PACK_KEY_GEN "${CMAKE_SOURCE_DIR}/cmake/utils/gen_pack_key.py")
file(MAKE_DIRECTORY "${MF_GENERATED_DIR}")

find_package(Python3 COMPONENTS Interpreter QUIET)
if(Python3_FOUND)
    set(MF_PACK_KEY_DEPS "${MF_PACK_KEY_GEN}")
    set(MF_PACK_KEY_ARGS --out "${MF_PACK_KEY_HEADER}")
    if(MF_PACK_KEY)
        list(APPEND MF_PACK_KEY_DEPS "${MF_PACK_KEY}")
        list(APPEND MF_PACK_KEY_ARGS --key "${MF_PACK_KEY}")
    endif()
    add_custom_command(
        OUTPUT "${MF_PACK_KEY_HEADER}"
        COMMAND ${Python3_EXECUTABLE} "${MF_PACK_KEY_GEN}" ${MF_PACK_KEY_ARGS}
        DEPENDS ${MF_PACK_KEY_DEPS}
        COMMENT "Generating pack_key_data.h"
        VERBATIM)
    set_source_files_properties("${SOURCE_DIR}/qcommon/pack_key.cpp" PROPERTIES OBJECT_DEPENDS "${MF_PACK_KEY_HEADER}")
elseif(MF_PACK_KEY)
    message(FATAL_ERROR "MF_PACK_KEY is set but Python 3 was not found to generate pack_key_data.h")
else()
    # no key and no Python, write an empty header
    file(WRITE "${MF_PACK_KEY_HEADER}"
        "// No key: this build reads plain paks only.\n#ifndef PACK_KEY_DATA_H\n#define PACK_KEY_DATA_H\n#include <cstddef>\n#define MF_PACK_KEY_CAP 1\nstatic inline size_t mf_pack_key_unpack( unsigned char * ) { return 0; }\n#endif\n")
endif()
list(APPEND CLIENT_INCLUDE_DIRS "${MF_GENERATED_DIR}")

set(SERVER_SOURCES
    sv_bot.cpp sv_ccmds.cpp sv_client.cpp sv_entity.cpp sv_game.cpp sv_init.cpp
    sv_main.cpp sv_net_chan.cpp sv_server.cpp sv_snapshot.cpp sv_world.cpp)
list(TRANSFORM SERVER_SOURCES PREPEND "${SOURCE_DIR}/server/")

set(CLIENT_SOURCES
    cl_assets.cpp cl_cgame.cpp cl_cin.cpp cl_console.cpp cl_input.cpp cl_keys.cpp cl_main.cpp cl_net_chan.cpp
    cl_parse.cpp cl_scrn.cpp cl_ui.cpp qal.cpp qal_lowpass.cpp snd_adpcm.cpp snd_codec.cpp snd_codec_wav.cpp snd_distance.cpp snd_dma.cpp snd_layers.cpp snd_main.cpp snd_mem.cpp snd_mix.cpp snd_mix_distance.cpp snd_openal.cpp snd_wavelet.cpp cl_avi.cpp snd_codec_ogg.cpp snd_codec_opus.cpp libmumblelink.cpp)
list(TRANSFORM CLIENT_SOURCES PREPEND "${SOURCE_DIR}/client/")

set(SYSTEM_SOURCES
    ${SOURCE_DIR}/sys/sys_main.cpp
    ${SOURCE_DIR}/sys/sys_processor.cpp
    ${SOURCE_DIR}/sys/con_log.cpp
    ${SOURCE_DIR}/qcommon/net_ip.cpp)

set(SDL_SOURCES
    ${SOURCE_DIR}/sdl/sdl_input.cpp
    ${SOURCE_DIR}/sdl/sdl_snd.cpp)

set(SDL_RENDERER_SOURCES
    ${SOURCE_DIR}/sdl/sdl_glimp.cpp
    ${SOURCE_DIR}/sdl/sdl_gamma.cpp)

# the collision code is always built optimised: every trace in the game goes through it, and its SIMD paths need inlining
if(NOT MSVC)
    set_source_files_properties(
        ${SOURCE_DIR}/qcommon/cm_trace.cpp ${SOURCE_DIR}/qcommon/cm_test.cpp ${SOURCE_DIR}/qcommon/cm_patch.cpp
        PROPERTIES COMPILE_OPTIONS "$<$<CONFIG:Debug>:-O2>")
endif()

# the CPU check must run on old CPUs
if(NOT MSVC AND ARCH STREQUAL "x86_64")
    set_source_files_properties(${SOURCE_DIR}/sys/sys_processor.cpp PROPERTIES COMPILE_OPTIONS "-march=x86-64;-fno-lto")
endif()
