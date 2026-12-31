include(ExternalProject)
find_package(Git REQUIRED)

set(SDL3_GIT_REPOSITORY "https://github.com/libsdl-org/SDL.git")
set(SDL3_GIT_TAG "release-3.4.22")

# One or the other. "NOT" is not an operator outside if(): written into
# set() it made the list "NOT;ON", which is true, and a shared build
# installed the static library as well.
set(SDL3_STATIC ON)
if(BUILD_SHARED_LIBS)
    set(SDL3_STATIC OFF)
endif()
set(SDL3_ARGS
    ${ftk_DEPS_ARGS}
    -DSDL_SHARED=${BUILD_SHARED_LIBS}
    -DSDL_STATIC=${SDL3_STATIC}
    -DSDL_DUMMYVIDEO=OFF
    -DSDL_OPENGL=ON
    -DSDL_OPENGLES=OFF
    -DSDL_ALSA=ON
    -DSDL_OSS=OFF
    -DSDL_JACK=OFF
    -DSDL_PIPEWIRE=ON
    -DSDL_PULSEAUDIO=ON
    -DSDL_SNDIO=OFF
    -DSDL_X11=ON
    -DSDL_X11_XSCRNSAVER=OFF
    -DSDL_X11_XTEST=OFF
    -DSDL_WAYLAND=ON
    -DSDL_RPI=OFF
    -DSDL_DIRECTX=OFF
    -DSDL_RENDER_D3D=OFF
    -DSDL_RENDER_METAL=OFF
    -DSDL_VIVANTE=OFF
    # Vulkan and Metal are for SDL's GPU API, which the GPU renderer draws
    # with: Metal on macOS and Vulkan elsewhere. SDL loads the Vulkan
    # library when a device is asked for, so nothing new is linked.
    -DSDL_VULKAN=ON
    -DSDL_METAL=ON
    -DSDL_GPU=ON
    -DSDL_KMSDRM=OFF
    -DSDL_RENDER=OFF
    -DSDL_JOYSTICK=OFF
    -DSDL_HAPTIC=OFF
    -DSDL_POWER=OFF
    -DSDL_SENSOR=OFF
    -DSDL_DIALOG=OFF
    # The camera, and the controller HID support, which is of no use
    # without joysticks: nothing here asks for either, and on iOS they
    # reference the capture and Bluetooth APIs, which the store wants a
    # purpose string for even when they are never called.
    -DSDL_CAMERA=OFF
    -DSDL_HIDAPI=OFF
    # SDL builds its test programs by default when it is the main project,
    # which it is in this superbuild: testffmpeg finds whatever FFmpeg is in
    # the install prefix and fails against it.
    -DSDL_TEST_LIBRARY=OFF
    -DSDL_TESTS=OFF
    -DSDL_EXAMPLES=OFF)

# Nine patches. One from upstream pull request #14157 (open): the Metal
# GPU driver makes a texture over an existing CVPixelBuffer's surface,
# which is how a frame the hardware decoded is drawn without a copy. Drop
# it when a release carries the change. Two are ours, for iOS: a number
# input gets the keyboard with the punctuation rather than the decimal
# pad, which has no minus sign and no colon; and a window made in a scene
# is on that scene's display, rather than wherever its position puts it,
# and an external display's window leaves the keyboard with the device's,
# so that an application can draw on a television while the iPad turns
# (SDL 3.4.22 puts a window in the scene of its display itself, and keeps
# the keyboard focus off an external display, but still makes its window
# the key window). The last is
# ours for Metal: a buffer Metal cannot make is a failure the caller
# sees, rather than a buffer with nothing in it that the next map or copy
# dereferences, which crashed on an iPad that had run out of memory. And
# one for the iOS simulator: its Metal device reports an older GPU family
# than the GPU driver asks for, whatever the Mac's GPU is, and draws with
# the Mac's GPU all the same. And one for Wayland: a window made full
# screen on a display before it is shown asks for it before its first
# commit, so that mutter does not place it on the monitor with the pointer
# first (DJV's secondary window flashed on the laptop before the TV).
# And one more for Wayland: leaving full screen after the display it was
# on is unplugged reaches the compositor, where it was dropped for want of
# that display, and the window stayed full screen on the other one.
# And one for a Shift held down in another window, so that a Shift+drag
# that is the window's first click is one (DJV #973): Windows presses it in
# SDL's keyboard state when the window gains the focus, and X11 reconciles
# the keyboard on a click that comes before the focus, as it otherwise does
# only on the focus. macOS needs nothing since SDL 3.4.22, which syncs the
# modifiers when a window becomes key.
# And one for a pen's side buttons on macOS: the press of a button goes by
# the button the event is for where the tablet's mask disagrees. A Wacom
# button set to the middle click is pressed with the mask of the right
# click, corrected on the next event, so every middle click began with a
# right click and opened a context menu.
ExternalProject_Add(
    SDL3
    PREFIX ${CMAKE_CURRENT_BINARY_DIR}/SDL3
    GIT_REPOSITORY ${SDL3_GIT_REPOSITORY}
    GIT_TAG ${SDL3_GIT_TAG}
    PATCH_COMMAND ${CMAKE_COMMAND}
        -DGIT_EXECUTABLE=${GIT_EXECUTABLE}
        -DPATCH_SOURCE_DIR=${CMAKE_CURRENT_BINARY_DIR}/SDL3/src/SDL3
        -DPATCH_FILE=${CMAKE_CURRENT_SOURCE_DIR}/SDL3-patch/pixelbuffer.patch
        -P ${CMAKE_CURRENT_LIST_DIR}/ApplyPatch.cmake
    COMMAND ${CMAKE_COMMAND}
        -DGIT_EXECUTABLE=${GIT_EXECUTABLE}
        -DPATCH_SOURCE_DIR=${CMAKE_CURRENT_BINARY_DIR}/SDL3/src/SDL3
        -DPATCH_FILE=${CMAKE_CURRENT_SOURCE_DIR}/SDL3-patch/keyboard.patch
        -P ${CMAKE_CURRENT_LIST_DIR}/ApplyPatch.cmake
    COMMAND ${CMAKE_COMMAND}
        -DGIT_EXECUTABLE=${GIT_EXECUTABLE}
        -DPATCH_SOURCE_DIR=${CMAKE_CURRENT_BINARY_DIR}/SDL3/src/SDL3
        -DPATCH_FILE=${CMAKE_CURRENT_SOURCE_DIR}/SDL3-patch/scene.patch
        -P ${CMAKE_CURRENT_LIST_DIR}/ApplyPatch.cmake
    COMMAND ${CMAKE_COMMAND}
        -DGIT_EXECUTABLE=${GIT_EXECUTABLE}
        -DPATCH_SOURCE_DIR=${CMAKE_CURRENT_BINARY_DIR}/SDL3/src/SDL3
        -DPATCH_FILE=${CMAKE_CURRENT_SOURCE_DIR}/SDL3-patch/buffer.patch
        -P ${CMAKE_CURRENT_LIST_DIR}/ApplyPatch.cmake
    COMMAND ${CMAKE_COMMAND}
        -DGIT_EXECUTABLE=${GIT_EXECUTABLE}
        -DPATCH_SOURCE_DIR=${CMAKE_CURRENT_BINARY_DIR}/SDL3/src/SDL3
        -DPATCH_FILE=${CMAKE_CURRENT_SOURCE_DIR}/SDL3-patch/simulator.patch
        -P ${CMAKE_CURRENT_LIST_DIR}/ApplyPatch.cmake
    COMMAND ${CMAKE_COMMAND}
        -DGIT_EXECUTABLE=${GIT_EXECUTABLE}
        -DPATCH_SOURCE_DIR=${CMAKE_CURRENT_BINARY_DIR}/SDL3/src/SDL3
        -DPATCH_FILE=${CMAKE_CURRENT_SOURCE_DIR}/SDL3-patch/wayland-fullscreen.patch
        -P ${CMAKE_CURRENT_LIST_DIR}/ApplyPatch.cmake
    COMMAND ${CMAKE_COMMAND}
        -DGIT_EXECUTABLE=${GIT_EXECUTABLE}
        -DPATCH_SOURCE_DIR=${CMAKE_CURRENT_BINARY_DIR}/SDL3/src/SDL3
        -DPATCH_FILE=${CMAKE_CURRENT_SOURCE_DIR}/SDL3-patch/wayland-unplug.patch
        -P ${CMAKE_CURRENT_LIST_DIR}/ApplyPatch.cmake
    COMMAND ${CMAKE_COMMAND}
        -DGIT_EXECUTABLE=${GIT_EXECUTABLE}
        -DPATCH_SOURCE_DIR=${CMAKE_CURRENT_BINARY_DIR}/SDL3/src/SDL3
        -DPATCH_FILE=${CMAKE_CURRENT_SOURCE_DIR}/SDL3-patch/focus-shift.patch
        -P ${CMAKE_CURRENT_LIST_DIR}/ApplyPatch.cmake
    COMMAND ${CMAKE_COMMAND}
        -DGIT_EXECUTABLE=${GIT_EXECUTABLE}
        -DPATCH_SOURCE_DIR=${CMAKE_CURRENT_BINARY_DIR}/SDL3/src/SDL3
        -DPATCH_FILE=${CMAKE_CURRENT_SOURCE_DIR}/SDL3-patch/pen-buttons.patch
        -P ${CMAKE_CURRENT_LIST_DIR}/ApplyPatch.cmake
    LIST_SEPARATOR |
    CMAKE_ARGS ${SDL3_ARGS})
