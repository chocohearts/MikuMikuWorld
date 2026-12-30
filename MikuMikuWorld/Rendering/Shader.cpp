#include "../IO.h"
#include "Shader.h"
#include <sstream>
#include <fstream>
#include <iostream>

using namespace IO;

namespace MikuMikuWorld
{
#ifdef __EMSCRIPTEN__
	// WebGL 2 uses GLSL ES 3.00. The desktop shaders use "#version 330 core".
	// Switch the version line and add a default float precision to fragment shaders.
	static std::string toWebGLShader(const std::string& code, bool fragment)
	{
		std::string out = code;
		const std::string version = "#version 330 core";
		const size_t pos = out.find(version);
		if (pos != std::string::npos)
			out.replace(pos, version.size(), "#version 300 es");

		if (fragment && out.find("precision ") == std::string::npos)
		{
			const size_t versionLine = out.find("#version");
			const size_t lineEnd = versionLine == std::string::npos ? std::string::npos : out.find('\n', versionLine);
			if (lineEnd != std::string::npos)
				out.insert(lineEnd + 1, "precision highp float;\n");
		}

		return out;
	}
#endif

	Shader::Shader(const std::string& name, const std::string& source)
	{
		this->name = name;
		compile(source);
	}

	Shader::~Shader()
	{
		glDeleteProgram(ID);
	}

	std::string Shader::getName() const
	{
		return name;
	}

	void Shader::compile(const std::string& source)
	{
		std::string vertexCode, fragmentCode;
		std::ifstream vertexFile, fragmentFile;
		vertexFile.exceptions(std::ifstream::failbit | std::ifstream::badbit);
		fragmentFile.exceptions(std::ifstream::failbit | std::ifstream::badbit);

#ifdef _WIN32
		std::wstring wSource = mbToWideStr(source);
#define MMW_SHADER_VERTEX_PATH (wSource + L".vert")
#define MMW_SHADER_FRAGMENT_PATH (wSource + L".frag")
#else
		// Emscripten and macOS file streams take narrow paths.
#define MMW_SHADER_VERTEX_PATH (source + ".vert")
#define MMW_SHADER_FRAGMENT_PATH (source + ".frag")
#endif

		try
		{
			vertexFile.open(MMW_SHADER_VERTEX_PATH);
			fragmentFile.open(MMW_SHADER_FRAGMENT_PATH);

			std::stringstream vertexStream, fragmnetStream;

			vertexStream << vertexFile.rdbuf();
			fragmnetStream << fragmentFile.rdbuf();

			vertexFile.close();
			fragmentFile.close();

			vertexCode = vertexStream.str();
			fragmentCode = fragmnetStream.str();
		}
		catch (std::ifstream::failure e)
		{
			std::cout << "SHADER::COMPILE: failed to read shader source\n" << e.what() << '\n';
		}

#ifdef __EMSCRIPTEN__
		vertexCode = toWebGLShader(vertexCode, false);
		fragmentCode = toWebGLShader(fragmentCode, true);
#endif

		const char* vShaderCode = vertexCode.c_str();
		const char* fShaderCode = fragmentCode.c_str();

		unsigned int vertex, fragment;
		int success;
		char log[512];

		vertex = glCreateShader(GL_VERTEX_SHADER);
		glShaderSource(vertex, 1, &vShaderCode, NULL);
		glCompileShader(vertex);

		glGetShaderiv(vertex, GL_COMPILE_STATUS, &success);
		if (!success)
		{
			glGetShaderInfoLog(vertex, 512, NULL, log);
			std::cout << "SHADER::VERTEX::COMPILATION_FAILED\n";
			std::cout << log;
		}

		fragment = glCreateShader(GL_FRAGMENT_SHADER);
		glShaderSource(fragment, 1, &fShaderCode, NULL);
		glCompileShader(fragment);

		glGetShaderiv(fragment, GL_COMPILE_STATUS, &success);
		if (!success)
		{
			glGetShaderInfoLog(fragment, 512, NULL, log);
			std::cout << "SHADER::FRAGMENT::COMPILATION_FAILED\n";
			std::cout << log;
		}

		ID = glCreateProgram();
		glAttachShader(ID, vertex);
		glAttachShader(ID, fragment);
		glLinkProgram(ID);

		glGetProgramiv(ID, GL_LINK_STATUS, &success);
		if (!success)
		{
			glGetProgramInfoLog(ID, 512, NULL, log);
			std::cout << "SHADER::PROGRAM::LINKING_FAILED\n";
			std::cout << log;
		}

		glDeleteShader(vertex);
		glDeleteShader(fragment);
	}

	GLint Shader::getUniformLoc(const std::string& name)
	{
		auto it = locMap.find(name);
		if (it == locMap.end())
		{
			GLint loc = glGetUniformLocation(ID, name.c_str());
			locMap.insert(std::pair<std::string, GLint>(name, loc));
			return loc;
		}
		else
		{
			return it->second;
		}
	}

	void Shader::use()
	{
		glUseProgram(ID);
	}

	void Shader::setBool(const std::string& name, bool value)
	{
		glUniform1i(getUniformLoc(name), (int)value);
	}

	void Shader::setInt(const std::string& name, int value)
	{
		glUniform1i(getUniformLoc(name), value);
	}

	void Shader::setFloat(const std::string& name, float value)
	{
		glUniform1f(getUniformLoc(name), value);
	}

	void Shader::setVec2(const std::string& name, DirectX::XMVECTOR value)
	{
		glUniform2fv(getUniformLoc(name), 1, (GLfloat*)&value);
	}

	void Shader::setVec3(const std::string& name, DirectX::XMVECTOR value)
	{
		glUniform3fv(getUniformLoc(name), 1, (GLfloat*)&value);
	}

	void Shader::setVec4(const std::string& name, DirectX::XMVECTOR value)
	{
		glUniform4fv(getUniformLoc(name), 1, (GLfloat*)&value);
	}

	void Shader::setMatrix4(const std::string& name, DirectX::XMMATRIX value)
	{
		DirectX::XMFLOAT4X4 mat;
		DirectX::XMStoreFloat4x4(&mat, value);
		glUniformMatrix4fv(getUniformLoc(name), 1, GL_FALSE, (GLfloat*)&mat.m[0][0]);
	}

}