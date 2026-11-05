# SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
#
# SPDX-License-Identifier: GPL-3.0-or-later

cmake_minimum_required(VERSION 3.13)

find_package(Qt6 QUIET)
if(Qt6_FOUND)
    set(QT_VERSION_MAJOR 6)
else()
    set(QT_VERSION_MAJOR 5)
endif()
find_package(Qt${QT_VERSION_MAJOR} REQUIRED COMPONENTS Core)

add_executable(ai-selection-cli main.cpp)

target_link_libraries(ai-selection-cli
    PRIVATE
    Qt${QT_VERSION_MAJOR}::Core
)

install(TARGETS ai-selection-cli DESTINATION bin)

# install agent skill to /usr/share/doc/ai-selection/skill
install(FILES ${PROJECT_SOURCE_DIR}/docs/skill/SKILL.md
        DESTINATION ${CMAKE_INSTALL_PREFIX}/share/doc/ai-selection/skill)
