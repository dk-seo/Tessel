#include "test_harness.hpp"
#include "tessel/platform/input.hpp"

#include <GLFW/glfw3.h>

TESSEL_TEST("platform.input", InputEdgeConsumption) {
    tessel::Input input;
    input.handle_key(GLFW_KEY_SPACE, GLFW_PRESS);
    input.begin_frame();
    EXPECT_TRUE(input.is_key_triggered(GLFW_KEY_SPACE));
    EXPECT_TRUE(input.consume_key_trigger(GLFW_KEY_SPACE));
    EXPECT_FALSE(input.is_key_triggered(GLFW_KEY_SPACE));

    input.handle_mouse_button(GLFW_MOUSE_BUTTON_LEFT, GLFW_PRESS);
    input.begin_frame();
    EXPECT_TRUE(input.is_mouse_triggered(GLFW_MOUSE_BUTTON_LEFT));
    input.clear_triggers();
    EXPECT_FALSE(input.is_mouse_triggered(GLFW_MOUSE_BUTTON_LEFT));
    EXPECT_TRUE(input.is_mouse_down(GLFW_MOUSE_BUTTON_LEFT));

    {
        tessel::Input temp;
        temp.detach();
    }
    EXPECT_TRUE(true);
}
