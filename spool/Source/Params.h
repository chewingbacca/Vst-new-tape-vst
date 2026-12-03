// Parameter definitions, APVTS layout and the macro mapping that produces SpParams.
#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "dsp/SpParams.h"

namespace sp
{
struct ParamInfo
{
    enum Type { Float, Bool, Choice, Int };
    juce::String id, name;
    Type type = Float;
    float min = 0.0f, max = 1.0f, def = 0.0f;
    float mid = 0.0f;              // value at the centre of the control (0 = linear)
    juce::String unit;             // "", "%", "ms", "s", "Hz", "dB", "st", "ct", "x"
    juce::StringArray choices;
    juce::String group;            // UI grouping hint
};

/// Every parameter, in host order. The splice lane uses ids "splice1_type" .. "splice16_type".
const std::vector<ParamInfo>& allParams();
const ParamInfo* findParam (const juce::String& id);

juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

/// Reads the parameter atomics and applies the macros.
class ParamReader
{
public:
    explicit ParamReader (juce::AudioProcessorValueTreeState&);
    void read (SpParams& out) const noexcept;

private:
    using P = std::atomic<float>*;
    P p_macro_age, p_macro_wobble, p_macro_heads, p_macro_splice, p_macro_pulse, p_macro_space, p_out_gain, p_key, p_scale, p_voice_mode, p_bend_range, p_master_tune, p_vel_sens, p_glide, p_osca_shape, p_osca_octave, p_oscb_shape, p_oscb_semi, p_oscb_fine, p_oscb_level, p_sub_level, p_noise_level, p_metal, p_flt_cutoff, p_flt_reso, p_flt_env, p_flt_key, p_print_a, p_print_d, p_print_s, p_flt_a, p_flt_d, p_flt_s, p_loop_sync, p_loop_div, p_loop_ms, p_rec_level, p_tape_tone, p_wear, p_fade, p_dropouts, p_hiss, p_wow, p_wow_rate, p_flutter, p_drift, p_attack, p_release, p_heads, p_head_offset, p_head_detune, p_split_amount, p_split_time, p_spread, p_wob_pitch, p_wob_rate, p_wob_damp, p_tilt_x, p_tilt_y, p_tilt_inertia, p_tilt_slosh, p_drift_rate, p_drift_depth, p_tilt_pan, p_tilt_tone, p_tilt_speed, p_lfo_rate, p_lfo_sync, p_lfo_div, p_lfo_shape, p_lfo_cutoff, p_lfo_speed, p_lfo_level, p_splice_on, p_splice_div, p_splice_prob, p_splice_mix, p_echo_on, p_echo_mix, p_echo_time, p_echo_feedback, p_echo_tone, p_echo_width, p_rev_on, p_rev_mode, p_rev_mix, p_rev_decay, p_rev_size, p_rev_bright, p_rev_shimmer, p_pulse_on, p_pulse_depth, p_pulse_rate, p_pulse_shape, p_eq_tilt, p_width, p_lim_on;
    P spliceType[kSteps];
};

} // namespace sp
