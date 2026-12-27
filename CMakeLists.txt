cmake_minimum_required(VERSION 3.22)
project(autoplace LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# fmt 11.2.0 (зависимость preloader) вызывает malloc/free без <stdlib.h>,
# и на новом NDK (libc++ 21) не компилируется
set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -include stdlib.h")

include(FetchContent)
FetchContent_Declare(preloader
    GIT_REPOSITORY https://github.com/LiteLDev/preloader-android.git
    GIT_TAG cc08b40a31471d3e2dedb267f5f17b28da2b0604)
FetchContent_MakeAvailable(preloader)

add_library(autoplace SHARED main.cpp Menu.cpp Touch.cpp)
target_link_libraries(autoplace PRIVATE preloader log android)
