# SPDX-FileCopyrightText: 2026 masterxq
# SPDX-License-Identifier: BSD-2-Clause

# Speech recognition as a service of its own: the keyboard and other programs of the session share
# one model, and its memory is gone when the service quits.
add_library(keyloom_segmenter STATIC segmenter.cpp segmenter.h)
target_include_directories(keyloom_segmenter PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})

add_executable(keyloom-speech-service
    main.cpp
    recorder.cpp
    recorder.h
    speechservice.cpp
    speechservice.h
    ../speech/melfeatures.cpp
    ../speech/melfeatures.h
    ../speech/numbers.cpp
    ../speech/numbers_en.cpp
    ../speech/numbers.h
    ../speech/transducer.cpp
    ../speech/transducer.h
)
# ONNX Runtime reports errors through C++ exceptions
kde_source_files_enable_exceptions(../speech/transducer.cpp)
target_include_directories(keyloom-speech-service PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/..)
target_link_libraries(keyloom-speech-service PRIVATE keyloom_segmenter Qt::Core Qt::DBus Qt::Multimedia onnxruntime::onnxruntime)
install(TARGETS keyloom-speech-service DESTINATION ${KDE_INSTALL_LIBEXECDIR})

configure_file(io.github.masterxq.Speech.service.in ${CMAKE_CURRENT_BINARY_DIR}/io.github.masterxq.Speech.service)
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/io.github.masterxq.Speech.service DESTINATION ${KDE_INSTALL_DBUSSERVICEDIR})
