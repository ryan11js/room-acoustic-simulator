/*******************************************************************************
 BEGIN_JUCE_MODULE_DECLARATION

  ID:                 acoustic_ui
  vendor:             prototypeaudio
  version:            0.1.0
  name:               Acoustic Space UI
  description:        Electric-blue look and feel, software 3D room viewport, plots, bar sliders
  license:            Proprietary
  minimumCppStandard: 20
  dependencies:       juce_gui_basics, juce_gui_extra, acoustic_model

 END_JUCE_MODULE_DECLARATION
*******************************************************************************/

#pragma once
#define ACOUSTIC_UI_H_INCLUDED

#include <juce_gui_basics/juce_gui_basics.h>
#include <juce_gui_extra/juce_gui_extra.h>
#include <acoustic_model/acoustic_model.h>

#include "ui/Palette.h"
#include "ui/ElectricBlueLookAndFeel.h"
#include "ui/Widgets.h"
#include "ui/RoomViewport.h"
#include "ui/PlotComponent.h"
