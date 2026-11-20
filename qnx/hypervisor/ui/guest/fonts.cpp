/* See fonts.hpp. The font files are carried inside the program as arrays made by build_ui.sh from third_party/. */
#include "fonts.hpp"

#include "font_data.h"   // roboto_regular[] and roboto_medium[]

namespace sdv::ui {

bool Fonts::bake()
{
    bool ok = title.bake(roboto_medium, 38.0F);
    ok = item.bake(roboto_medium, 30.0F) && ok;
    ok = label.bake(roboto_medium, 22.0F) && ok;
    ok = sub.bake(roboto_regular, 20.0F) && ok;
    ok = note.bake(roboto_regular, 18.0F) && ok;
    ok = num.bake(roboto_medium, 44.0F) && ok;
    return ok;
}

}  // namespace sdv::ui
