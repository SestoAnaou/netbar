cmake_minimum_required(VERSION 3.16)
project(NetBar LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)

find_package(Qt6 REQUIRED COMPONENTS Core Network Sql Widgets Charts)

add_executable(netbar_server
    server/main.cpp
    server/server.cpp
    server/server.h
    server/billing.cpp
    server/records.cpp
    server/billing.h
    server/timewheel.h
)
target_link_libraries(netbar_server PRIVATE Qt6::Core Qt6::Network Qt6::Sql)

add_executable(netbar_client
    client/main.cpp
    client/mainwindow.cpp
    client/mainwindow.h
    client/style.cpp
    client/network/connection.cpp
    client/network/apiclient.cpp
    client/network/apiclient.h
    client/widgets/components.cpp
    client/widgets/components.h
    client/pages/assistant.cpp
    client/pages/dashboard.cpp
    client/pages/login.cpp
    client/pages/machines.cpp
    client/pages/members.cpp
    client/pages/pricing.cpp
    client/pages/reports.cpp
    client/pages/transactions.cpp
    common/pricing.h
    client/charts.cpp
    client/widgets/machinecard.cpp
    client/widgets/machinecard.h
    client/widgets/floorplanwidget.cpp
    client/widgets/floorplanwidget.h
    client/theme.h
    assets/resources.qrc
)
target_include_directories(netbar_client PRIVATE client client/widgets)
target_link_libraries(netbar_client PRIVATE Qt6::Core Qt6::Network Qt6::Widgets Qt6::Charts)

add_executable(netbar_ai
    ai/main.cpp
    ai/aiserver.cpp
    ai/aiserver.h
)
target_link_libraries(netbar_ai PRIVATE Qt6::Core Qt6::Network)

foreach(target netbar_server netbar_client netbar_ai)
    target_include_directories(${target} PRIVATE common)
endforeach()

include(CTest)
if(BUILD_TESTING)
    add_executable(netbar_boundaries tests/boundaries.cpp server/billing.cpp server/billing.h server/records.cpp)
    target_include_directories(netbar_boundaries PRIVATE common server)
    target_link_libraries(netbar_boundaries PRIVATE Qt6::Core Qt6::Network Qt6::Sql)
    add_test(NAME billing_boundaries COMMAND netbar_boundaries)
endif()
