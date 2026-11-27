cmake_minimum_required(VERSION 3.20)
project(cui-image-viewer C)

set(CMAKE_C_STANDARD 11)

# CUI：从上游拉取（MIT），单依赖
include(FetchContent)
FetchContent_Declare(cui
    GIT_REPOSITORY https://github.com/yappologistic/CUI.git
    GIT_TAG        v1.5.0
    GIT_SHALLOW    TRUE)
FetchContent_MakeAvailable(cui)

add_executable(image_viewer image_viewer.c image_viewer.rc)
target_link_libraries(image_viewer PRIVATE cui::cui)
cui_app_target(image_viewer)   # 无控制台窗口，只链接用到的库代码
