#!/usr/bin/env bash
# Builds and runs one host test folder, or all of them. From WSL:
#   bash tests/run.sh            all
#   bash tests/run.sh menu       one folder
set -uo pipefail
cd "$(dirname "$0")"
SK=../../code/nrf_emulator/pgpemu_xiao
declare -A SRC=(
  [anim]="anim_logic_test.cpp:$SK/pp_anim_logic.cpp $SK/pp_feedback_logic.cpp"
  [settings]="settings_logic_test.cpp:$SK/pp_settings_logic.cpp"
  [menu]="menu_logic_test.cpp:$SK/pp_menu_logic.cpp"
  [menuitems]="menu_items_test.cpp:$SK/pp_menu_logic.cpp $SK/pp_menu_items.cpp ../preview/menu_stubs.cpp $SK/pp_gachi_logic.cpp $SK/pp_gachi_pack.cpp $SK/pp_gachi_sprites.cpp $SK/pp_gachi_standin.cpp ../support/pack_file.cpp"
  [touch]="touch_logic_test.cpp:$SK/pp_touch_logic.cpp"
  [battery]="battery_logic_test.cpp:$SK/pp_battery_logic.cpp"
  [layout]="layout_test.cpp:$SK/pp_gachi_layout.cpp $SK/pp_home_focus.cpp $SK/pp_home_condition.cpp $SK/pp_touch_logic.cpp"
  [feedback]="feedback_logic_test.cpp:$SK/pp_feedback_logic.cpp"
  [logstore]="log_store_test.cpp:$SK/pp_feedback_log_store.cpp"
  [sleep]="sleep_night_test.cpp:$SK/pp_sleep_night.cpp"
  [gachilogic]="gachi_logic_test.cpp:$SK/pp_gachi_logic.cpp $SK/pp_gachi_pack.cpp ../support/pack_file.cpp"
  [gachibattle]="gachi_battle_test.cpp:$SK/pp_gachi_battle.cpp"
  [gachisave]="gachi_save_test.cpp:$SK/pp_gachi_save.cpp $SK/pp_gachi_logic.cpp $SK/pp_gachi_pack.cpp ../support/pack_file.cpp"
  [gachiflow]="gachi_flow_test.cpp:$SK/pp_gachi_flow.cpp $SK/pp_gachi_battle.cpp"
  [gachitext]="gachi_text_test.cpp:$SK/pp_gachi_text.cpp"
  [gachistage]="gachi_stage_test.cpp:$SK/pp_gachi_stage.cpp $SK/pp_stage_marks.cpp"
  [stagemarks]="stage_marks_test.cpp:$SK/pp_stage_marks.cpp"
  [gachisession]="gachi_session_test.cpp:$SK/pp_gachi_session.cpp $SK/pp_gachi_save.cpp $SK/pp_gachi_logic.cpp $SK/pp_gachi_pack.cpp ../support/pack_file.cpp"
  [diag]="diag_test.cpp:$SK/pp_diag_log.cpp $SK/pp_diag_text.cpp"
  [gachifiles]="gachi_files_test.cpp:$SK/pp_gachi_files.cpp"
  [gachisprites]="gachi_sprites_test.cpp:$SK/pp_gachi_sprites.cpp $SK/pp_gachi_standin.cpp $SK/pp_gachi_pack.cpp ../support/pack_file.cpp"
  [gachipack]="gachi_pack_test.cpp:$SK/pp_gachi_pack.cpp ../support/pack_file.cpp"
  [gachistreak]="gachi_streak_test.cpp:$SK/pp_gachi_streak.cpp"
  [gachitracks]="gachi_tracks_test.cpp:$SK/pp_gachi_tracks.cpp"
  [gachidirector]="gachi_director_test.cpp:$SK/pp_gachi_director.cpp $SK/pp_gachi_streak.cpp"
  [demoscript]="demo_script_test.cpp:$SK/pp_demo_script.cpp $SK/pp_gachi_director.cpp $SK/pp_gachi_streak.cpp"
  [gachiart]="gachi_art_test.cpp:$SK/pp_gachi_art.cpp $SK/pp_gachi_roles.cpp $SK/pp_gachi_rich.cpp $SK/pp_gachi_art_store.cpp $SK/pp_gachi_pack.cpp"
)
fail=0
for dir in "${@:-anim settings menu menuitems touch battery layout feedback logstore sleep gachilogic gachibattle gachisave gachiflow gachitext gachistage stagemarks gachipack gachisession gachifiles gachisprites gachiart gachistreak gachitracks gachidirector demoscript diag}"; do
  for d in $dir; do
    entry="${SRC[$d]:-}"
    if [[ -z "$entry" ]]; then echo "unknown test folder: $d"; fail=1; continue; fi
    test="${entry%%:*}"; sources="${entry#*:}"
    folder="$d"; if [[ "$d" == "logstore" ]]; then folder="feedback"; fi
    extra=""
    if [[ "$d" == "menuitems" ]]; then folder="menu"; extra="-I../preview -I../preview/stub -DARDUINO=100 -DARDUINO_NRF52840_CLUE"; fi
    if [[ "$d" == "gachilogic" || "$d" == "gachibattle" || "$d" == "gachisave" || "$d" == "gachiflow" || "$d" == "gachitext" || "$d" == "gachistage" || "$d" == "stagemarks" || "$d" == "gachipack" || "$d" == "gachisession" || "$d" == "gachifiles" || "$d" == "gachisprites" || "$d" == "gachiart" || "$d" == "gachistreak" || "$d" == "gachitracks" || "$d" == "gachidirector" || "$d" == "demoscript" ]]; then folder="gachi"; fi
    ( cd "$folder" && g++ -std=c++17 -Wall -Wextra -Werror -I"$SK" -I../support $extra "$test" $sources -o /tmp/pp_test_$d && /tmp/pp_test_$d ) || fail=1
  done
done
exit $fail
