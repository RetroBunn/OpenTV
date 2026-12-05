/*
 * Speech Dispatcher's spd_module_main.h includes <spd_audio.h>, which Speech Dispatcher
 * does not install (0.12.1 does not, and nor does its source as it stands).  What a
 * module needs of it is AudioTrack and AudioFormat, which are in <spd_audio_plugin.h>,
 * and that is installed.  harness/build_linux.sh puts this directory after Speech
 * Dispatcher's own, so a spd_audio.h that is installed is the one used.
 */
#ifndef OPENTV_SPD_AUDIO_H
#define OPENTV_SPD_AUDIO_H
#include <spd_audio_plugin.h>
#endif
