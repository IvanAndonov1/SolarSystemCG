#include <iostream>
#include <glad/glad.h>

// ВАЖНО: имплементацията на stb_image да е само в ТОЗИ .cpp,
// за да няма multiple definition грешки при линкване.
#define STB_IMAGE_IMPLEMENTATION
#include "stb_image.h"

#include "Texture.h"

// Функция за зареждане на 2D текстура от файл и създаване на OpenGL texture обект
Texture loadTexture(const char* path)
{
    Texture tex; // Структурата, в която пазим id, width, height, channels

    // Настройка: обръщаме изображението по вертикала (OpenGL очаква (0,0) долу)
    stbi_set_flip_vertically_on_load(true);

    // Зареждаме изображението от файл в RAM
    // data -> указател към пикселите
    unsigned char* data = stbi_load(path, &tex.width, &tex.height, &tex.channels, 0);
    if (!data)
    {
        // Ако не успеем да прочетем файла -> лог на грешка, връщаме празна текстура
        std::cerr << "Failed to load texture: " << path << std::endl;
        return tex;
    }

    // Генерираме нов OpenGL texture обект и взимаме неговото id
    glGenTextures(1, &tex.id);
    glBindTexture(GL_TEXTURE_2D, tex.id);

    // Определяме формата според броя цветови канали в изображението
    // 1 канал  -> GL_RED
    // 3 канала -> GL_RGB
    // 4 канала -> GL_RGBA (с алфа)
    GLenum format = GL_RGB;
    if (tex.channels == 1)      format = GL_RED;
    else if (tex.channels == 3) format = GL_RGB;
    else if (tex.channels == 4) format = GL_RGBA;

    // Качваме пикселните данни в GPU паметта
    glTexImage2D(
        GL_TEXTURE_2D,  // цел (2D текстура)
        0,              // mipmap ниво (0 = основното)
        format,         // вътрешен формат в GPU
        tex.width,      // ширина на изображението
        tex.height,     // височина на изображението
        0,              // border (винаги 0)
        format,         // формат на подадените данни
        GL_UNSIGNED_BYTE,// тип на всеки цветови компонент
        data            // указател към пикселите
    );

    // Генерираме mipmap-и за тази текстура (по-добро качество при отдалечаване)
    glGenerateMipmap(GL_TEXTURE_2D);

    // Параметри за поведение при повтаряне на текстурата по X (S) и Y (T)
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT); // повторение по хоризонтала
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT); // повторение по вертикала

    // Филтриране:
    // MIN_FILTER - когато текстурата се смалява, използваме линейна интерполация с mipmap-и
    // MAG_FILTER - когато се увеличава, използваме линейна интерполация
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);

    // Освобождаваме CPU паметта – след като сме качили данните в GPU, не ни трябват в RAM
    stbi_image_free(data);

    // Връщаме попълнената Texture структура (с валидно OpenGL id)
    return tex;
}
