/*
 * SPDX-FileCopyrightText: Copyright 2020-2026 OpenRTX Contributors
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#ifndef CSK6_CODEC_H
#define CSK6_CODEC_H

#include <interfaces/audio.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * Direction of a codec device, passed as its audioDevice configuration with
 * a cast to (const void *).
 */
enum Csk6CodecMode {
    CSK6_CODEC_MODE_OUTPUT = 0, ///< Playback to the speaker or radio
    CSK6_CODEC_MODE_INPUT = 1,  ///< Capture from the microphone or radio
};

/**
 * Gain of a codec channel, in dB.
 */
struct csk6codecGain {
    int8_t analog;  ///< Analog gain.
    int8_t digital; ///< Digital gain.
};

/**
 * Codec configuration of a board: the gains of its ADC and DAC channels, and
 * which channel, 0 for left or 1 for right, each source and sink uses.
 */
struct csk6codecCfg {
    struct csk6codecGain adcLeft;  ///< Left ADC channel.
    struct csk6codecGain adcRight; ///< Right ADC channel.
    struct csk6codecGain dacLeft;  ///< Left DAC channel.
    struct csk6codecGain dacRight; ///< Right DAC channel.
    uint8_t micSpkChannel;         ///< Channel of the microphone and speaker.
    uint8_t rtxChannel;            ///< Channel of the radio, both ways.
    bool bypassHpf2;               ///< Bypass the ADC HPF2, for a baseband.
};

/**
 * Audio through the CSK6 codec and DSP: one 48 kHz stereo stream each way, on
 * the channels of the board configuration. The device configuration is an
 * enum Csk6CodecMode.
 */
extern const struct audioDriver csk6_codec_audio_driver;

/**
 * Configure the codec and open the DSP streams on the calling thread, then
 * start the audio worker. Call once, at startup.
 *
 * @param cfg: codec configuration.
 * @param beepDone: called from the audio worker once a stopped beep has left
 * the DSP; it must not block, nor call the codec.
 * @return zero on success, a negative error code on failure, in which case
 * no worker runs.
 */
int csk6codec_init(const struct csk6codecCfg *cfg, void (*beepDone)(void));

/**
 * Cancel streams, join the worker and release DSP audio resources. Call once,
 * at shutdown, and only after a successful csk6codec_init(); the codec can't
 * be started again.
 */
void csk6codec_terminate(void);

/**
 * Enable or disable DSP audio for a board-selected route, once the audio
 * worker has started or stopped the DSP streams it needs. A DSP that doesn't
 * respond within a second is logged, and the route stays requested.
 * The caller handles GPIOs and radio AF muxing, and passes only valid,
 * compatible routes.
 *
 * @param source: audio source.
 * @param sink: audio destination.
 * @param enabled: true to enable, false to disable and cancel its stream.
 * @return 0 once the route is requested, -EBUSY if the codec stayed busy for
 * a second, leaving the route unchanged, or -ENODEV if the codec is stopped.
 */
int csk6codec_setRoute(enum AudioSource source, enum AudioSink sink,
                       bool enabled);

/**
 * Peak microphone magnitude of the last captured DSP frame.
 *
 * @return peak from 0 to 32768, 0 while the microphone is not captured.
 */
uint16_t csk6codec_getMicPeak(void);

/**
 * Play a tone on the speaker channel, mixed with whatever plays there, until
 * stopped. Once stopped, playback goes on until the tone has left the DSP,
 * then the codec calls the beepDone function given to csk6codec_init().
 *
 * @param freq: tone frequency in Hz, 0 to stop it.
 */
void csk6codec_setBeep(uint16_t freq);

#ifdef __cplusplus
}
#endif

#endif /* CSK6_CODEC_H */
