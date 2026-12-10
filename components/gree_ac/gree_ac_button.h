// based on: https://github.com/DomiStyle/esphome-panasonic-ac
#pragma once

#include "esphome/components/button/button.h"
#include "esphome/core/component.h"

namespace esphome {
namespace gree_ac {

class GreeACButton : public button::Button, public Component {
    protected:
        void press_action() override {}
};

}  // namespace gree_ac
}  // namespace esphome
