cmake_minimum_required(VERSION 3.10)
project(video_stream VERSION 1.0.0 LANGUAGES CXX)

find_package(PkgConfig REQUIRED)

pkg_check_modules(GST REQUIRED gstreamer-1.0 gstreamer-app-1.0)
pkg_check_modules(IIO REQUIRED libiio)

include_directories(${GST_INCLUDE_DIRS} ${IIO_INCLUDE_DIRS} ./)

add_definitions(${GST_CFLAGS_OTHER})

add_executable(${PROJECT_NAME} video_stream.cpp)

target_link_libraries(${PROJECT_NAME} ${GST_LIBRARIES} ${IIO_LIBRARIES})

install(TARGETS video_stream DESTINATION /usr/local/bin)

set(CPACK_GENERATOR "DEB")
set(CPACK_PACKAGE_CONTACT "anzhichao456@163.com")
set(CPACK_DEBIAN_PACKAGE_MAINTAINER "ANZHICHAO")
set(CPACK_PACKAGE_VERSION_MAJOR "${PROJECT_VERSION_MAJOR}")
set(CPACK_PACKAGE_VERSION_MINOR "${PROJECT_VERSION_MINOR}")
set(CPACK_PACKAGE_VERSION_PATCH "0")

include(CPack)
