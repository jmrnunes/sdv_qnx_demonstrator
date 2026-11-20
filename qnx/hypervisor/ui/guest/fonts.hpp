/* The fonts of the user interface: Roboto in several sizes, baked once at start-up (C++17, docs/studies/S12). */
#ifndef SDV_GUEST_FONTS_HPP
#define SDV_GUEST_FONTS_HPP
#include "../common/font.hpp"

namespace sdv::ui {

struct Fonts {
    Font title;
    Font item;
    Font label;
    Font sub;
    Font note;
    Font num;

    /* Returns false if one of the fonts could not be baked. */
    bool bake();
};

}  // namespace sdv::ui
#endif
