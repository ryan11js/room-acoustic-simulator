/*******************************************************************************
 BEGIN_JUCE_MODULE_DECLARATION

  ID:                 acoustic_model
  vendor:             prototypeaudio
  version:            0.1.0
  name:               Acoustic Space model
  description:        Room model JSON serialisation, preset library, WAV/CSV export helpers
  license:            Proprietary
  minimumCppStandard: 20
  dependencies:       juce_core, juce_audio_basics, juce_audio_formats

 END_JUCE_MODULE_DECLARATION
*******************************************************************************/

#pragma once
#define ACOUSTIC_MODEL_H_INCLUDED

#include <juce_core/juce_core.h>
#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_audio_formats/juce_audio_formats.h>

#include <functional>
#include <map>
#include <mutex>

#include <roomcore/Room.h>
#include <roomcore/Engine.h>
#include <roomcore/IRSynth.h>
#include <roomcore/Convolver.h>
#include <roomcore/Analysis.h>
#include <roomcore/SignalAnalysis.h>
#include <roomcore/Filterbank.h>
#include <roomcore/AirAbsorption.h>
#include <roomcore/PresetFactory.h>
#include <roomcore/MaterialModels.h>

#include "model/RoomJson.h"
#include "model/PresetLibrary.h"
#include "model/Export.h"
#include "model/Units.h"
