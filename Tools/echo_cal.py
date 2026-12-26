"""echo_cal.py: plays the same shot at several raw decay settings and records them all in one go (rec_cal.wav, 9 s each)"""
import unreal
W = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_game_world(); P = unreal.GameplayStatics.get_player_pawn(W, 0); C = lambda s: unreal.SystemLibrary.execute_console_command(W, s)
for c in (unreal.Enemy, unreal.AHTestSpawner):
    for e in unreal.GameplayStatics.get_all_actors_of_class(W, c): e.destroy_actor()
M = next(getattr(unreal, n) for n in dir(unreal) if hasattr(getattr(unreal, n), 'start_recording_output'))
V = [.4, .8, 1.5, 3, 5, 9, 14]; S = unreal.load_asset('/Game/Recorded/Audio/SW_Gun_Shot_01'); A = unreal.new_object(unreal.SoundAttenuation); s = A.get_editor_property('attenuation')
for k, v in dict(attenuate=True, spatialize=False, enable_reverb_send=True, reverb_wet_level_min=.75, reverb_wet_level_max=1.).items(): s.set_editor_property(k, v)
A.set_editor_property('attenuation', s); T = [0.0, -1]; M.start_recording_output(W, 70, None)
def tick(dt):
    T[0] += dt; i = int(T[0] // 9); ph = T[0] - i * 9
    if i >= len(V):
        unreal.unregister_slate_post_tick_callback(H); M.stop_recording_output(W, unreal.AudioRecordingExportType.WAV_FILE, 'rec_cal', '', None); C('AH.EchoRaw 0'); unreal.log('CAL DONE'); return
    if T[1] < 2 * i: C('AH.EchoRaw %g' % V[i]); T[1] = 2 * i
    if ph > 3 and T[1] == 2 * i: unreal.GameplayStatics.play_sound_at_location(W, S, P.get_actor_location(), unreal.Rotator(), 1.0, 1.0, 0.0, A); T[1] = 2 * i + 1
H = unreal.register_slate_post_tick_callback(tick); unreal.log('CAL START')
