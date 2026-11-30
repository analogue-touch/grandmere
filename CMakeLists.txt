cmake_minimum_required(VERSION 3.22)
project(Grandmere VERSION 0.1.0)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_subdirectory(JUCE)

juce_add_plugin(Grandmere
    COMPANY_NAME "Analogue Touch"
    # code du fabricant inchangé : c'est lui (avec PLUGIN_CODE) qui identifie le plugin dans les
    # projets déjà enregistrés ; le changer les empêcherait de le retrouver
    PLUGIN_MANUFACTURER_CODE Touf
    PLUGIN_CODE Gmer
    FORMATS VST3 Standalone
    PRODUCT_NAME "Grandmere"
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
    VST3_CATEGORIES Instrument Synth Mono)

target_sources(Grandmere PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp)

# Police pixel de la façade : Silkscreen (Jason Kottke, licence SIL OFL 1.1, voir
# ressources/Silkscreen-OFL.txt), intégrée au plugin
juce_add_binary_data(GrandmereDonnees SOURCES ressources/Silkscreen-Regular.ttf)
set_target_properties(GrandmereDonnees PROPERTIES POSITION_INDEPENDENT_CODE ON)

target_compile_definitions(Grandmere PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)

target_link_libraries(Grandmere
    PRIVATE GrandmereDonnees juce::juce_audio_utils juce::juce_dsp
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags juce::juce_recommended_warning_flags)

if(MSVC)
    target_compile_options(Grandmere PRIVATE /utf-8)
endif()

# Outil de test : rend des notes hors DAW et écrit un WAV
juce_add_console_app(GrandmereRender PRODUCT_NAME "GrandmereRender")
target_sources(GrandmereRender PRIVATE
    Tools/Render.cpp
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp)
target_compile_definitions(GrandmereRender PRIVATE
    JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_STANDALONE_APPLICATION=1 GRANDMERE_NO_PLUGIN_ENTRY=1)
target_link_libraries(GrandmereRender
    PRIVATE GrandmereDonnees juce::juce_audio_utils juce::juce_dsp
    PUBLIC juce::juce_recommended_config_flags)
if(MSVC)
    target_compile_options(GrandmereRender PRIVATE /utf-8)
endif()

# Banc de mesure : héberge un VST3 et enregistre ses réponses à des signaux de test
# (outil de travail, absent du dépôt public)
if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/Tools/Banc.cpp)
juce_add_console_app(GrandmereBanc PRODUCT_NAME "GrandmereBanc")
target_sources(GrandmereBanc PRIVATE Tools/Banc.cpp)
target_compile_definitions(GrandmereBanc PRIVATE
    JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_PLUGINHOST_VST3=1 JUCE_MODAL_LOOPS_PERMITTED=1)
target_link_libraries(GrandmereBanc
    PRIVATE juce::juce_audio_processors
    PUBLIC juce::juce_recommended_config_flags)
if(MSVC)
    target_compile_options(GrandmereBanc PRIVATE /utf-8)
endif()
endif()

# Banc de l'interface : chronomètre le dessin de la façade (entière, une diode, un bouton)
juce_add_console_app(GrandmereBancUI PRODUCT_NAME "GrandmereBancUI")
target_sources(GrandmereBancUI PRIVATE
    Tools/BancInterface.cpp
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp)
target_compile_definitions(GrandmereBancUI PRIVATE
    JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_STANDALONE_APPLICATION=1 GRANDMERE_NO_PLUGIN_ENTRY=1)
target_link_libraries(GrandmereBancUI
    PRIVATE GrandmereDonnees juce::juce_audio_utils juce::juce_dsp
    PUBLIC juce::juce_recommended_config_flags)
if(MSVC)
    target_compile_options(GrandmereBancUI PRIVATE /utf-8)
endif()
