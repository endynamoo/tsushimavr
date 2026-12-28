# Remove TsushimaVR from the game folder, and put back the game's own graphics settings.
#
#   powershell -ExecutionPolicy Bypass -File uninstall.ps1 [-GameDir <folder>] [-Yes]
#
# Without -GameDir, the folder that this script is in is used. It is installed next to
# the game as TsushimaVR-uninstall.ps1, with TsushimaVR-uninstall.bat to start it, and the
# launcher's Uninstall button runs it as well (with -WaitFor, so that the launcher can be
# removed too).
#
# Removed: the mod (tsushimavr.asi), its settings and logs, the launcher, and this script.
# The ASI loader is only removed if no other .asi mod is left that needs it. ViGEmBus (no
# longer needed by the mod, legacy only) and the Visual C++ runtime are left installed if you
# installed them, as other programs use them too: remove them in Windows' Installed apps if
# nothing else needs them.
#
# For tests only: -GraphicsKey uses another key under HKCU instead of the game's, and
# -NoPause does not wait for Enter at the end.
param([string]$GameDir = $PSScriptRoot, [switch]$Yes, [int]$WaitFor = 0,
      [string]$GraphicsKey = "Software\Sucker Punch Productions\Ghost of Tsushima DIRECTOR'S CUT\Graphics",
      [switch]$NoPause)

$ErrorActionPreference = 'Stop'

function Wait-ForEnter {
    if (-not $NoPause) { Read-Host 'Press Enter to close' | Out-Null }
}

function Stop-WithMessage([string]$text) {
    Write-Host $text -ForegroundColor Red
    Wait-ForEnter
    exit 1
}

if (-not (Test-Path -LiteralPath (Join-Path $GameDir 'GhostOfTsushima.exe'))) {
    Stop-WithMessage "The game is not in $GameDir. Put this script in the game folder, or use -GameDir."
}
if ($WaitFor -gt 0) {
    Wait-Process -Id $WaitFor -Timeout 15 -ErrorAction SilentlyContinue
}
$running = Get-Process GhostOfTsushima -ErrorAction SilentlyContinue |
    Where-Object { -not $_.Path -or $_.Path -eq (Join-Path $GameDir 'GhostOfTsushima.exe') }
if ($running) {
    Stop-WithMessage 'Close the game first: it writes its settings when it closes.'
}

Write-Host "This removes Genko: Fallen Tsushima (TsushimaVR) from $GameDir"
Write-Host 'and puts back the graphics settings you had before the launcher changed them.'
if (-not $Yes) {
    $answer = Read-Host 'Remove it? (y/n)'
    if ($answer -notmatch '^(y|yes)$') { Write-Host 'Nothing was changed.'; exit 0 }
}

# 1. The game's own graphics settings, kept by the launcher before it first changed them.
$state = Join-Path $GameDir 'tsushimavr_launcher.ini'
$key = "HKCU:\$GraphicsKey"
if ((Test-Path -LiteralPath $state) -and (Test-Path -LiteralPath $key)) {
    $restored = 0
    foreach ($line in Get-Content -LiteralPath $state -Encoding UTF8) {
        if ($line -match '^original\.([A-Za-z0-9]+)=(\d+)$') {
            $name = $Matches[1]
            if ($null -ne (Get-ItemProperty -LiteralPath $key).$name) {
                Set-ItemProperty -LiteralPath $key -Name $name -Value ([uint32]$Matches[2]) -Type DWord
                $restored++
            }
        }
    }
    Write-Host "Graphics settings put back: $restored"
} else {
    Write-Host 'The launcher never changed the graphics settings.'
}

# 2. The mod's files. Only these names are removed: nothing of the game's own.
$names = @(
    'tsushimavr.asi', 'tsushimavr.ini', 'tsushimavr_cbv.bin', 'tsushimavr_launcher.ini',
    'TsushimaVR.exe', 'TsushimaVR-INSTALL.md', 'TsushimaVR-safe-mode.bat', 'jin_body.obj', 'pose_trace.bin',
    # how far a start got, the crash handler's dump, safe mode and D3D12 breadcrumbs
    'tsushimavr_progress.txt', 'tsushimavr_crash.dmp', 'safe_mode.txt', 'dred.txt', 'crash_dump.txt', 'tsushimavr_write_test.tmp',
    # the mod's own state: the guide's first opening was turned off (guide_seen=1)
    'tsushimavr_state.txt',
    # the mod's shipped switches already offered (core/ShippedDefaults.h), and the launcher's
    # developer mode's choices for one run (core/RunOverride.h)
    'tsushimavr_shipped.txt', 'launcher_run.txt',
    # the switch-file migration's record (core/SwitchMigrate.h); its backups are *.bak-*, below
    'tsushimavr_migrated.txt',
    # the craft bank's probe: what it still owes (game/CraftBank.cpp)
    'tsushimavr_craft_probe.ini',
    # the followers: whether a copied person was seen on the player's side (game/FollowersGame.cpp)
    'tsushimavr_followers.ini',
    # gear.txt's inventory (game/Gear.h): its save, a write in progress, a broken one set aside
    'tsushimavr_gear.json', 'tsushimavr_gear.json.tmp', 'tsushimavr_gear.json.bad',
    # skill_tree.txt's last state (game/SkillTreeSave.h): its backup, a damaged one, writes in progress
    'tsushimavr_skills.json', 'tsushimavr_skills.json.bak', 'tsushimavr_skills.json.bad', 'tsushimavr_skills.json.tmp', 'tsushimavr_skills.json.bak.tmp', 'tsushimavr_skills.json.bad.tmp',
    # creator.txt's look, the samurai creator's (game/SamuraiCreator.h): the same three
    'tsushimavr_look.json', 'tsushimavr_look.json.tmp', 'tsushimavr_look.json.bad',
    # the rig's joint names kept between starts, for the body chosen (game/RigMap.h kRigFileName)
    'tsushimavr_rig.ini', 'tsushimavr_rig.ini.tmp', 'tsushimavr_rig.try',
    # where the game's saves are (game/ModSave.h): the switch only; the saves in 'TsushimaVR Save' stay (below)
    'save.txt', 'tutorials.txt', 'progression.txt', 'item_banner.txt', 'items.txt',
    # the mod's pipelines it leaves out (after a crash in the driver's shader compiler, or by hand)
    'no_highlight_pipeline.txt', 'no_sparks_pipeline.txt', 'no_flame_pipeline.txt', 'no_bolt_pipeline.txt', 'no_paper_pipeline.txt', 'no_panel_pipeline.txt',
    'no_gadget_meshes_pipeline.txt', 'no_hud_pipeline.txt', 'no_calibration_panel_pipeline.txt', 'no_vignette_pipeline.txt', 'no_skip_ring_pipeline.txt', 'no_title_grade_pipeline.txt',
    'no_controller_overlay_pipeline.txt', 'no_vr_menu_pipeline.txt', 'no_stereo_reproject_pipeline.txt', 'no_sharpen_pipeline.txt', 'no_menu_realm_pipeline.txt', 'no_menu_lobby_pipeline.txt',
    # native_stereo.txt `on`'s crash guard (its first stretch; game/SyncStereoGame.cpp), and why
    # it failed when it did (game/NativeStereoFailure.h, the launcher shows it once)
    'native_stereo_try.txt', 'native_stereo_failed.txt',
    # the NVIDIA driver's threads keep their own stacks (platform/DriverStack.h)
    'no_driver_stack_fix.txt',
    # the process ends at ExitProcess (platform/ExitGuard.h)
    'no_fast_exit.txt',
    # the headset on the game's queue, not its own (xr/HeadTracking.cpp HeadsetQueue)
    'xr_game_queue.txt',
    # settings (docs/LAUNCHER-SETTINGS.md), and the launcher's own
    'flat_mode.txt', 'xr_runtime.txt',
    'no_sword_draw.txt', 'realistic_grab.txt', 'force_pull_speed.txt', 'sword_weight.txt',
    'no_ground_rays.txt', 'no_blade_stick.txt', 'weapon_physics.txt', 'no_highlight.txt', 'bow_bend.txt', 'eye_tag.txt', 'xr_capture.txt', 'controller_overlay.txt', 'launcher_dev.txt', 'no_heavy_swing.txt', 'no_arrow_assist.txt', 'no_gadget_meshes.txt', 'no_sword_hold.txt',
    'no_sword_turn.txt', 'sword_curve.txt', 'real_hits.txt', 'physical_blocks.txt',
    'no_block_effects.txt', 'window_sparks.txt', 'enemy_guards.txt', 'enemy_react.txt', 'guard_stagger.txt', 'gofu.txt', 'hitodama.txt', 'shield_stop.txt', 'blade_body.txt', 'physical_sword.txt',
    'no_sword_body.txt', 'blade_wipe.txt', 'tanto.txt', 'tanto_probe.txt', 'movement_probe.txt', 'grab_prefer.txt', 'grab_system.txt', 'hand_interact.txt', 'walkup.txt', 'auto_traverse.txt', 'auto_interact.txt', 'scabbard.txt', 'dual_wield.txt', 'no_throw_release.txt', 'no_weapon_grip.txt', 'no_two_hand.txt', 'second_grip.txt', 'no_sheathe_guard.txt', 'no_weapon_pull.txt', 'no_weapon_collide.txt', 'hand_to_hand.txt', 'parry_kick.txt', 'hand_signs.txt', 'jutsu.txt', 'ki.txt', 'ghost_host.txt', 'weapon_finder.txt', 'no_katana.txt', 'ridge_draw.txt', 'ki_levels.txt', 'classes.txt', 'spirit_creator.txt', 'reinforce.txt', 'followers_probe.txt', 'followers.txt', 'economy.txt', 'villages.txt',
    'sparks.txt', 'shield_sounds.txt',
    'anchors.txt', 'no_rein_anchors.txt', 'no_reins_follow_hands.txt',
    'hand_touch.txt', 'self_touch.txt', 'open_hand.txt', 'fingers.txt',
    'no_touch_haptics.txt', 'haptics.txt', 'no_jin_arms.txt', 'no_body_follow.txt', 'no_leg_follow.txt',
    'no_body_turn.txt', 'no_walk_turn.txt', 'no_reach_buffer.txt', 'show_head.txt',
    'eye_offset.txt', 'hand_offset.txt', 'elbow_lift.txt', 'forearm_twist.txt', 'room_scale.txt',
    'no_room_steps.txt', 'no_saddle_lead.txt', 'no_mount_lead_zero.txt', 'no_upright.txt', 'no_riding_upright.txt', 'no_horse_back.txt',
    'no_climb_release.txt', 'no_roll_release.txt', 'no_thatch_hop.txt', 'stereo_on.txt',
    'no_view_fill.txt', 'shadow_distance.txt', 'grass_detail.txt', 'foliage.txt', 'stereo_profile.txt', 'game_hud.txt', 'hud_hide.txt', 'hud_style.txt', 'perf_meter.txt', 'flat_ui.txt', 'upscale.txt', 'vr_aa.txt', 'resolution.txt', 'tsushimavr_headset.txt', 'steady_render.txt', 'no_steady_render.txt', 'keep_tutorial_freeze.txt', 'prompt_stop.txt', 'more_attackers.txt',
    'more_enemies.txt', 'heap_net.txt', 'oni.txt', 'intro_horde.txt', 'recoil.txt', 'vr_bow.txt', 'quiver_mesh.txt', 'map_scroll.txt', 'thumb_rest.txt', 'standoffs.txt', 'challenge.txt', 'mushin.txt', 'raiken.txt', 'ibuki.txt', 'voice_slow.txt', 'mushin_wind.txt', 'mushin_layers.txt', 'sunshine.txt', 'legends_world.txt', 'kage_kubi.txt', 'iai.txt', 'no_guard_cut.txt', 'bow_grips.txt', 'bow_nock.txt', 'game_parry.txt', 'chi_homura.txt', 'grass_touch.txt', 'kanashibari.txt', 'urami.txt', 'sumigakure.txt', 'onibi.txt', 'tsukumo.txt', 'ikazuchi.txt', 'jutsu_loadout.txt', 'skill_tree.txt', 'controller.txt', 'handedness.txt', 'no_sense_fixes.txt', 'no_controls_card.txt',
    'damage_by_hit.txt', 'damage_power.txt', 'damage.txt', 'dismember.txt', 'no_glints.txt', 'attack_tell.txt', 'death_anims.txt', 'death_probe.txt', 'corpse_probe.txt', 'ragdoll.txt', 'corpse_hits.txt', 'hit_react.txt', 'enemy_weapons.txt', 'blood.txt', 'gash.txt', 'finishers.txt', 'finisher_old_feel.txt', 'combat_pace.txt', 'lunge.txt', 'animal_hits.txt', 'prop_hits.txt', 'back_slot.txt', 'fsr_framegen.txt', 'game_fg.txt', 'headset_rate.txt', 'controller_profiles.txt',
    'arrow_deflect.txt', 'infinite_arrows.txt', 'infinite_resolve.txt', 'torso_gadgets.txt', 'multi_hold.txt', 'kunai_pose.txt', 'dismount_draw.txt',
    'horse_sword.txt', 'hud.txt', 'vr_ui.txt', 'no_floating_ui.txt', 'no_fade_spinner.txt', 'floating_screen.txt', 'no_hud_split.txt', 'no_clean_world.txt', 'no_hud_tint_guard.txt', 'hud_trace.txt', 'ui_window.txt', 'no_cutscene_pov.txt', 'cutscene_pov.txt', 'cutscene_arms.txt', 'cutscene_skip.txt', 'title_scene.txt', 'systemic_dump.txt', 'game_menu.txt', 'jin_buffs.txt', 'wartable.txt', 'story.txt', 'spirit.txt', 'place.txt', 'battlefield.txt', 'zones.txt', 'legends_enemies.txt', 'appearance.txt', 'cutscene_skip_muted.txt', 'flat_ff.txt', 'skip_seek.txt', 'skip_probe.txt', 'main_menu.txt', 'menu_button.txt', 'auto_continue.txt', 'seamless_boot.txt', 'debug_panel.txt', 'fps_cap.txt', 'boot_menu.txt', 'skip_splash.txt', 'skip_candidate.txt', 'sound_probe.txt', 'mushin_sound.txt', 'sound_block.txt', 'villages_capture.txt', 'occupation_dump.txt', 'crunch_occupy.txt', 'fortress.txt', 'fortress_changes.txt', 'raids.txt', 'overrun.txt', 'overrun_state.txt', 'liberation.txt', 'fortress_react.txt', 'quests.txt', 'title_background.txt', 'gear.txt', 'equipment.txt', 'jump.txt', 'inventory.txt', 'item_models.txt', 'perks.txt', 'creator.txt', 'unlock_fast_travel.txt',
    # auto calibration (docs/AUTO-CALIBRATION.md): the switch, the launcher's request, the
    # reach scale and the record (its backups are *.before_calibration, below)
    'auto_calibrate.txt', 'calibrate_now.txt', 'reach.txt', 'calibration.ini',
    'no_calibration_prompt.txt', 'calibrated_this_start.txt', 'handover_early.txt', 'handover_late.txt', 'rein_bisect.txt', 'rein_attach_probe.txt', 'rein_rope_probe.txt',
    'turn_mode.txt', 'snap_fade.txt', 'comfort_vignette.txt', 'no_combat_fx.txt', 'combat_fx.txt', 'peripheral_cues.txt', 'no_peripheral_cues.txt',
    # Jin's head parts in the view only (docs/HEADWEAR.md)
    'hide_hair.txt', 'hide_mask.txt', 'hide_helmet.txt', 'headwear.txt', 'headwear_probe.txt', 'head_view.txt',
    # the VR menu (docs/VR-MENU.md)
    'no_vr_menu.txt', 'no_prayer_pose.txt', 'prayer_pose.txt',
    # the VR controllers' way into the game (xr/PadInject.h; the direct asks, game/DirectAsk.h) and its probe
    'vr_input.txt', 'input_probe.txt',
    # for tests and development
    'audio_probe.txt', 'body_test.txt', 'body_yaw.txt', 'bone_parent_probe.txt',
    'camera_boom.txt', 'camera_eye.txt', 'camera_pitch.txt', 'camera_reset.txt',
    'camera_target.txt', 'camera_up.txt', 'camera_yaw.txt', 'cutscene_hold.txt',
    'debug_overlay.txt', 'enemy_scan.txt', 'first_person.txt', 'focus_game.txt',
    'hand_mount.txt', 'hand_mount_capture.txt', 'legacy_camera_hooks.txt', 'neck_offset.txt',
    'no_horse_hold.txt', 'no_horse_straight.txt', 'no_horse_turn.txt', 'no_pair_hold.txt',
    'no_square.txt', 'no_thatch_hide.txt', 'pose_latency.txt', 'pose_test.txt',
    'pose_trace.txt', 'proj_slice1.txt', 'proj_test.txt', 'proxy_arms_rest.txt',
    'proxy_body.txt', 'proxy_render.txt', 'recenter.txt', 'riding_hide.txt', 'rig_scan.txt',
    'stereo_ipd.txt', 'stereo_toe.txt', 'training_mode.txt', 'view_patch.txt', 'view_near.txt', 'cutscene_dof.txt',
    'block_records.txt', 'combat_records.txt', 'pad_cmd.txt', 'unsupported_build.txt',
    'no_move_view.txt', 'aim_target.txt', 'auto_center.txt', 'fake_attack.txt',
    'first_person_cameras.txt', 'guard_break.txt', 'guard_react.txt', 'hit_kind.txt',
    'hit_log.txt', 'hit_tag.txt', 'horse_call.txt', 'horse_gaze_steer.txt', 'melee_tags.txt',
    'pair_react.txt', 'parry_swing.txt', 'parry_timing.txt', 'pole_parry.txt', 'dodge_counter.txt', 'tanto_impale.txt', 'plan_probe.txt',
    'react_browse.txt', 'react_solo.txt', 'record_states.txt', 'ride_camera.txt', 'camera_legacy.txt', 'eye_anchor.txt', 'eye_sphere_hide.txt', 'sneak.txt', 'lean_body.txt', 'collar.txt', 'body_cull.txt',
    'ride_steer.txt', 'draw_trace.txt', 'slice.txt', 'native_stereo.txt', 'game_depth.txt', 'standoff_probe.txt', 'reins.txt', 'no_rein_mount.txt', 'rein_mount.txt', 'auto_mount.txt', 'arm_sprint.txt', 'gadget_probe.txt', 'fake_guard.txt', 'fake_events.txt', 'pair_trace.txt', 'enemy_dodge.txt', 'guard_window_block.txt', 'wave_trace.txt', 'dxbc_shaders.txt', 'anchor_bubble.txt', 'enemy_defend.txt', 'enemy_block_anim.txt', 'kage_kill_anim.txt',
    'blade_layers.txt',
    # diagnostics of the launcher's Debug tab (docs/DEBUG-TOOLS.md), and what they record
    'combat_trace.txt', 'miss_mark.txt', 'sync_marks.txt', 'enemy_census.txt', 'jin_states.txt', 'combat_fx_probe.txt',
    'hit_snaps.bin', 'state_snaps.bin', 'death_trace.csv', 'recording.txt'
)
$patterns = @('tsushimavr*.log', 'scan_*.txt', 'enemy_scan_*.txt', 'draw_trace_*.log', 'hud_trace_*.log', 'combat_fx_probe_*.log', 'occupation_dump_*.log', 'occupation_dump_*.csv', 'systemic_dump_*.log', 'systemic_tasks_*.csv', 'story_probe_*.log', 'story_tasks_*.csv', 'battlefield_probe_*.log', 'game_menu_dump_*.log', 'arrival_moves.log', '*.before_calibration', '*.txt.bak-*')
$removed = 0
foreach ($name in $names) {
    $path = Join-Path $GameDir $name
    if (Test-Path -LiteralPath $path -PathType Leaf) { Remove-Item -LiteralPath $path -Force; $removed++ }
    $off = "$path.off"
    if (Test-Path -LiteralPath $off -PathType Leaf) { Remove-Item -LiteralPath $off -Force; $removed++ }
}
foreach ($pattern in $patterns) {
    foreach ($file in Get-ChildItem -LiteralPath $GameDir -Filter $pattern -File) {
        Remove-Item -LiteralPath $file.FullName -Force; $removed++
    }
}
$assets = Join-Path $GameDir 'assets'
foreach ($name in 'proxy_body.bin', 'proxy_body.json', 'gadget_models.bin') {
    $path = Join-Path $assets $name
    if (Test-Path -LiteralPath $path -PathType Leaf) { Remove-Item -LiteralPath $path -Force; $removed++ }
}
if ((Test-Path -LiteralPath $assets) -and -not (Get-ChildItem -LiteralPath $assets -Force)) {
    Remove-Item -LiteralPath $assets -Force
}
# The release's licences and manifest, what the launcher's installer wrote (installed.txt),
# its staging folder ('update') and the dated backups of earlier versions (backup-*).
$docs = Join-Path $GameDir 'TsushimaVR'
# Security hardening (audit 2026-12-07): a folder link (junction or symlink) is removed itself
# and never followed, so a link planted inside these folders can't make the uninstaller delete
# files somewhere else. Windows PowerShell 5.1's Remove-Item -Recurse can follow junctions.
function Remove-TreeNoLinks([string]$Path) {
    $item = Get-Item -LiteralPath $Path -Force -ErrorAction SilentlyContinue
    if (-not $item) { return }
    if ($item.Attributes -band [IO.FileAttributes]::ReparsePoint) {
        if ($item.PSIsContainer) { [IO.Directory]::Delete($item.FullName, $false) } else { [IO.File]::Delete($item.FullName) }
        return
    }
    if ($item.PSIsContainer) {
        foreach ($child in @(Get-ChildItem -LiteralPath $item.FullName -Force -ErrorAction SilentlyContinue)) {
            Remove-TreeNoLinks $child.FullName
        }
        [IO.Directory]::Delete($item.FullName, $false)
    } else {
        Remove-Item -LiteralPath $item.FullName -Force
    }
}
foreach ($name in 'LICENSE', 'THIRD_PARTY_NOTICES.md', 'manifest.txt', 'installed.txt') {
    $path = Join-Path $docs $name
    if (Test-Path -LiteralPath $path -PathType Leaf) { Remove-Item -LiteralPath $path -Force; $removed++ }
}
if (Test-Path -LiteralPath $docs) {
    # 'clips': the Controls page's clips (docs/CONTROL-CLIPS.md).
    foreach ($folder in @(Get-ChildItem -LiteralPath $docs -Directory -Filter 'backup-*') + @(Get-ChildItem -LiteralPath $docs -Directory -Filter 'update') + @(Get-ChildItem -LiteralPath $docs -Directory -Filter 'clips')) {
        Remove-TreeNoLinks $folder.FullName; $removed++
    }
}
# The launcher's own log and downloads (the installer's), outside the game folder.
$launcherData = Join-Path $env:LOCALAPPDATA 'TsushimaVR'
if ($env:LOCALAPPDATA -and (Test-Path -LiteralPath $launcherData)) {
    Remove-TreeNoLinks $launcherData; $removed++
}
# The mod's preview of the headset's image (HeadTracking.cpp WritePreviewBmp), in %TEMP%.
if ($env:TEMP) {
    $preview = Join-Path $env:TEMP 'tsushimavr'
    foreach ($name in 'xr_preview.bmp', 'xr_preview.tmp') {
        $path = Join-Path $preview $name
        if (Test-Path -LiteralPath $path -PathType Leaf) { Remove-Item -LiteralPath $path -Force; $removed++ }
    }
    if ((Test-Path -LiteralPath $preview) -and -not (Get-ChildItem -LiteralPath $preview -Force)) {
        Remove-Item -LiteralPath $preview -Force
    }
}
if ((Test-Path -LiteralPath $docs) -and -not (Get-ChildItem -LiteralPath $docs -Force)) {
    Remove-Item -LiteralPath $docs -Force
}
Write-Host "Files removed: $removed"

# 3. The ASI loader, if no other mod needs it.
$others = @()
foreach ($folder in $GameDir, (Join-Path $GameDir 'scripts'), (Join-Path $GameDir 'plugins')) {
    if (Test-Path -LiteralPath $folder) {
        $others += Get-ChildItem -LiteralPath $folder -Filter '*.asi' -File
    }
}
foreach ($name in 'd3d12.dll', 'dinput8.dll', 'winmm.dll', 'version.dll', 'dsound.dll', 'dxgi.dll') {
    $path = Join-Path $GameDir $name
    if (-not (Test-Path -LiteralPath $path -PathType Leaf)) { continue }
    $product = (Get-Item -LiteralPath $path).VersionInfo.ProductName
    if ($product -notmatch 'ASI.?Loader') { continue }
    if ($others.Count -gt 0) {
        Write-Host "Kept the ASI loader ($name): other mods use it: $($others.Name -join ', ')"
    } else {
        Remove-Item -LiteralPath $path -Force
        Write-Host "ASI loader removed ($name)"
    }
}

# The mod's saves (docs/MOD-SAVE.md) are the player's: never removed here.
$modSaves = Join-Path $GameDir 'TsushimaVR Save'
if (Test-Path -LiteralPath $modSaves) {
    Write-Host "Your TsushimaVR saves were kept: $modSaves"
    Write-Host 'Delete that folder yourself if you no longer want them. Your original saves in Documents were never changed.'
}

Write-Host 'Genko: Fallen Tsushima (TsushimaVR) is removed. If you installed ViGEmBus (older versions needed it) or'
Write-Host "the Visual C++ runtime, they are still there: remove them in Windows' Installed apps if nothing else needs them."

# 4. This script and the .bat that starts it, once they have finished. Only installed
# copies are removed (named TsushimaVR-uninstall), never the one in the source.
$self = $PSCommandPath
if ($self -and (Split-Path -Leaf $self) -eq 'TsushimaVR-uninstall.ps1') {
    $bat = Join-Path (Split-Path $self) 'TsushimaVR-uninstall.bat'
    Start-Process -WindowStyle Hidden cmd.exe -ArgumentList "/c ping 127.0.0.1 -n 4 > nul & del /f /q `"$self`" `"$bat`""
}
Wait-ForEnter
