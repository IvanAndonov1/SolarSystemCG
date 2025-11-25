#pragma once
#include <glad/glad.h>

// Структура, която описва една 2D текстура в OpenGL
// - id       -> OpenGL идентификатор на текстурата (glGenTextures)
// - width    -> ширина на изображението в пиксели
// - height   -> височина на изображението в пиксели
// - channels -> брой цветови канали (1 = grayscale, 3 = RGB, 4 = RGBA)
struct Texture
{
    unsigned int id = 0; // 0 означава "няма валидна текстура"
    int width  = 0;
    int height = 0;
    int channels = 0;
};

// Функция, която зарежда изображение от файл и създава OpenGL текстура.
// Връща попълнена структура Texture (с id, width, height, channels).
Texture loadTexture(const char* path);
