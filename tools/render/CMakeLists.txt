# Outil hors plugin : compile le processeur + la fenetre de Breath sous Linux, verifie le moteur et exporte des captures PNG
cmake_minimum_required(VERSION 3.22)
project(BreathRender VERSION 1.0.0)
set(CMAKE_CXX_STANDARD 17)
add_subdirectory(${JUCE_DIR} JUCE)
set(W ${CMAKE_CURRENT_SOURCE_DIR}/../..)
file(STRINGS ${W}/CMakeLists.txt BR_PRJ REGEX "^project\\(Breath VERSION")
string(REGEX MATCH "[0-9]+\\.[0-9]+\\.[0-9]+" BR_VER "${BR_PRJ}")
juce_add_binary_data(BreathAssets SOURCES
  ${W}/assets/chassis_2x.png
  ${W}/assets/button_frames_2x.png
  ${W}/assets/vu_slot_overlay_2x.png
  ${W}/assets/led_off_2x.png
  ${W}/assets/led_on_2x.png
  ${W}/assets/knob_big_2x_couronne.png
  ${W}/assets/knob_big_2x_centre.png
  ${W}/assets/knob_big_2x_reflet.png
  ${W}/assets/knob_trim_2x_couronne.png
  ${W}/assets/knob_trim_2x_centre.png
  ${W}/assets/knob_trim_2x_reflet.png
  ${W}/assets/icon_power.svg
  ${W}/assets/icon_link.svg
  ${W}/fonts/Poppins-Regular.ttf ${W}/fonts/Poppins-Medium.ttf ${W}/fonts/Poppins-Bold.ttf ${W}/fonts/IBMPlexMono-SemiBold.ttf)
juce_add_console_app(BreathRender PRODUCT_NAME "BreathRender")
target_sources(BreathRender PRIVATE main.cpp ${W}/PluginProcessor.cpp ${W}/PluginEditor.cpp ${W}/WindowMinSize.cpp)
target_include_directories(BreathRender PRIVATE ${W})
target_compile_definitions(BreathRender PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_ALSA=0 JUCE_JACK=0
  JUCE_USE_XRANDR=0 JUCE_USE_XINERAMA=0 JUCE_USE_XCURSOR=0 JUCE_USE_XSHM=0 JucePlugin_Name="Breath" JucePlugin_VersionString="${BR_VER}"
  JucePlugin_Build_VST3=0 JUCE_STANDALONE_APPLICATION=1 JUCE_MODAL_LOOPS_PERMITTED=1)
target_link_libraries(BreathRender PRIVATE BreathAssets juce::juce_audio_utils juce::juce_dsp juce::juce_recommended_config_flags)
