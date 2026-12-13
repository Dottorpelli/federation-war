#pragma once

// The overlay substitutes the build number once, before compiling both the
// native tests and stta-re.dll. No file reads, string formatting or allocations
// at draw time. The original game's four-byte version field is never changed.
namespace fw031::menu {
inline constexpr char label[] = "Federation War G8.14@BUILD@";

struct Footer {
    float right;
    float top;
    bool visible;
};

constexpr Footer place(float right, float top, int height, int original_width, int mod_width) noexcept {
    constexpr float inset = 8.0f;
    if (height <= 0 || original_width <= 0 || mod_width <= 0 ||
        static_cast<float>(mod_width) > right - inset) return {0, 0, false};
    const float left_of_original = right - static_cast<float>(original_width) - 12.0f;
    if (left_of_original - static_cast<float>(mod_width) >= inset)
        return {left_of_original, top, true};
    const float above = top - static_cast<float>(height) - 1.0f;
    return {right, above, above >= 0.0f};
}
}  // namespace fw031::menu
