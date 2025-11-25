// Shader.h
#pragma once
#include <glad/glad.h>
#include <glm/glm.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <iostream>
#include <string>

// Структура за управление на един OpenGL shader програмa (vertex + fragment)
struct Shader
{
    unsigned int id; // OpenGL идентификатор на shader програмата (glCreateProgram)

    // Конструктор – компилира подадените vertex и fragment шейдъри от подадените C-string-ове
    Shader(const char* vertexSrc, const char* fragmentSrc)
    {
        // Създаване и компилация на vertex shader
        unsigned int vs = glCreateShader(GL_VERTEX_SHADER);
        glShaderSource(vs, 1, &vertexSrc, nullptr); // подаваме изходния код
        glCompileShader(vs);
        checkCompileErrors(vs, "VERTEX");           // проверка за грешки при компилация

        // Създаване и компилация на fragment shader
        unsigned int fs = glCreateShader(GL_FRAGMENT_SHADER);
        glShaderSource(fs, 1, &fragmentSrc, nullptr);
        glCompileShader(fs);
        checkCompileErrors(fs, "FRAGMENT");

        // Създаване на shader програмата и закачане на двата шейдъра към нея
        id = glCreateProgram();
        glAttachShader(id, vs);
        glAttachShader(id, fs);
        glLinkProgram(id);                         // линкване на програмата
        checkCompileErrors(id, "PROGRAM");         // проверка за грешки при линкване

        // След като са линкнати, вече не ни трябват отделните шейдъри
        glDeleteShader(vs);
        glDeleteShader(fs);
    }

    // Активиране на shader програмата (glUseProgram)
    void use() const { glUseProgram(id); }

    // Задаване на float uniform (например uTime, uAlpha и т.н.)
    void setFloat(const char* name, float value) const
    {
        int loc = glGetUniformLocation(id, name); // намираме локация на uniform-а по име
        if (loc != -1) glUniform1f(loc, value);
    }

    // Задаване на int uniform (например sampler2D, bool флагове и т.н.)
    void setInt(const char* name, int value) const
    {
        int loc = glGetUniformLocation(id, name);
        if (loc != -1) glUniform1i(loc, value);
    }

    // Задаване на vec2 uniform (два float-а – например размер на екрана)
    void setVec2(const char* name, float x, float y) const
    {
        int loc = glGetUniformLocation(id, name);
        if (loc != -1) glUniform2f(loc, x, y);
    }

    // Задаване на vec3 uniform по три отделни компоненти
    void setVec3(const char* name, float x, float y, float z) const
    {
        int loc = glGetUniformLocation(id, name);
        if (loc != -1) glUniform3f(loc, x, y, z);
    }

    // Задаване на vec3 uniform директно с glm::vec3
    void setVec3(const char* name, const glm::vec3& v) const
    {
        setVec3(name, v.x, v.y, v.z);
    }

    // Задаване на матрица 4x4 (mat4 uniform) – използваме glm::value_ptr
    void setMat4(const char* name, const glm::mat4& m) const
    {
        int loc = glGetUniformLocation(id, name);
        if (loc != -1)
            glUniformMatrix4fv(loc, 1, GL_FALSE, glm::value_ptr(m));
    }

private:
    // Проверка за грешки при компилация/линкване на шейдър или програма
    static void checkCompileErrors(unsigned int shader, const char* type)
    {
        int success;
        char infoLog[1024];

        // Ако е "PROGRAM" – проверяваме линкването на shader програмата
        if (std::string(type) == "PROGRAM")
        {
            glGetProgramiv(shader, GL_LINK_STATUS, &success);
            if (!success)
            {
                glGetProgramInfoLog(shader, 1024, nullptr, infoLog);
                std::cerr << "ERROR::SHADER::PROGRAM::LINKING_FAILED\n"
                          << infoLog << std::endl;
            }
        }
        else
        {
            // Иначе е отделен шейдър (VERTEX или FRAGMENT) – проверяваме компилацията
            glGetShaderiv(shader, GL_COMPILE_STATUS, &success);
            if (!success)
            {
                glGetShaderInfoLog(shader, 1024, nullptr, infoLog);
                std::cerr << "ERROR::SHADER::" << type << "::COMPILATION_FAILED\n"
                          << infoLog << std::endl;
            }
        }
    }
};
