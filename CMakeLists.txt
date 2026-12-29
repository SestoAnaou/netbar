cmake_minimum_required(VERSION 3.16)
project(NetBar LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

find_package(Qt6 REQUIRED COMPONENTS Core Network Sql Widgets)

add_executable(netbar_server
    server/main.cpp
    server/server.cpp
    server/server.h
    server/billing.cpp
    server/billing.h
    server/timewheel.h
)
target_link_libraries(netbar_server PRIVATE Qt6::Core Qt6::Network Qt6::Sql)

add_executable(netbar_client
    client/main.cpp
    client/mainwindow.cpp
    client/mainwindow.h
)
target_link_libraries(netbar_client PRIVATE Qt6::Core Qt6::Network Qt6::Widgets)

add_executable(netbar_ai
    ai/main.cpp
    ai/aiserver.cpp
    ai/aiserver.h
)
target_link_libraries(netbar_ai PRIVATE Qt6::Core Qt6::Network)

foreach(target netbar_server netbar_client netbar_ai)
    target_include_directories(${target} PRIVATE common)
endforeach()
