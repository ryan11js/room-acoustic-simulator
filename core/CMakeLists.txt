add_library(RoomCore STATIC
    src/roomcore/Bands.cpp
    src/roomcore/Geometry.cpp
    src/roomcore/Bvh.cpp
    src/roomcore/MaterialDatabase.cpp
    src/roomcore/MaterialModels.cpp
    src/roomcore/Room.cpp
    src/roomcore/AirAbsorption.cpp
    src/roomcore/ImageSource.cpp
    src/roomcore/RayTracer.cpp
    src/roomcore/Fft.cpp
    src/roomcore/Filterbank.cpp
    src/roomcore/Receiver.cpp
    src/roomcore/IRSynth.cpp
    src/roomcore/Convolver.cpp
    src/roomcore/Analysis.cpp
    src/roomcore/SignalAnalysis.cpp
    src/roomcore/Engine.cpp
    src/roomcore/PresetFactory.cpp)

target_include_directories(RoomCore PUBLIC src)
target_compile_features(RoomCore PUBLIC cxx_std_20)

if(MSVC)
    target_compile_options(RoomCore PRIVATE /W4 /MP /permissive- /wd4100)
    target_compile_definitions(RoomCore PUBLIC _USE_MATH_DEFINES NOMINMAX)
endif()
