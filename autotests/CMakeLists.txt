# SPDX-FileCopyrightText: 2026 Aleix Pol <aleixpol@kde.org>
# SPDX-FileCopyrightText: 2026 masterxq
# SPDX-License-Identifier: BSD-2-Clause

find_package(Qt6 ${QT_MIN_VERSION} REQUIRED COMPONENTS Test)
include(ECMAddTests)

ecm_add_test(textmirrortest.cpp
    TEST_NAME textmirrortest
    LINK_LIBRARIES keyloom_core Qt::Test
)

ecm_add_test(numberstest.cpp ${CMAKE_SOURCE_DIR}/src/speech/numbers.cpp
    TEST_NAME numberstest
    LINK_LIBRARIES Qt::Core Qt::Test
)
target_include_directories(numberstest PRIVATE ${CMAKE_SOURCE_DIR}/src)

ecm_add_test(numbersentest.cpp ${CMAKE_SOURCE_DIR}/src/speech/numbers_en.cpp
    TEST_NAME numbersentest
    LINK_LIBRARIES Qt::Core Qt::Test
)
target_include_directories(numbersentest PRIVATE ${CMAKE_SOURCE_DIR}/src)

ecm_add_test(segmentertest.cpp
    TEST_NAME segmentertest
    LINK_LIBRARIES keyloom_segmenter Qt::Test
)
