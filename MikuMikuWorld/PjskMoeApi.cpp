#include "PjskMoeApi.h"
#include "File.h"
#include "IO.h"
#include "SusSerializer.h"
#include <json.hpp>
#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <map>
#include <system_error>
#include <utility>
#ifdef _WIN32
#include <Windows.h>
#include <winhttp.h>
#pragma comment(lib, "winhttp.lib")
#endif

namespace MikuMikuWorld::PjskMoe
{
	const char* const SERVERS[SERVER_COUNT] = { "jp", "en", "cn", "tw", "kr" };
	const char* const SERVER_LABELS[SERVER_COUNT] = { "JP", "EN", "CN", "TW", "KR" };

	namespace
	{
		const char* const MASTER_DOMAINS[] = { "https://metadata.pjsk.moe", "https://metadata.exmeaning.com" };
		const char* const ASSET_DOMAINS[] = { "https://storage.pjsk.moe", "https://storage.exmeaning.com" };

		std::string toUpperCopy(std::string str)
		{
			std::transform(str.begin(), str.end(), str.begin(), [](unsigned char c) { return (char)std::toupper(c); });
			return str;
		}

		bool ensureDirectory(const std::string& path)
		{
			std::error_code error;
#ifdef _WIN32
			const std::filesystem::path fsPath(IO::mbToWideStr(path));
#else
			const std::filesystem::path fsPath(path);
#endif
			std::filesystem::create_directories(fsPath, error);
			return std::filesystem::is_directory(fsPath, error);
		}

		bool removeFileQuiet(const std::string& path)
		{
			std::error_code error;
#ifdef _WIN32
			return std::filesystem::remove(std::filesystem::path(IO::mbToWideStr(path)), error);
#else
			return std::filesystem::remove(std::filesystem::path(path), error);
#endif
		}

		bool renameFile(const std::string& from, const std::string& to)
		{
			std::error_code error;
#ifdef _WIN32
			std::filesystem::rename(std::filesystem::path(IO::mbToWideStr(from)), std::filesystem::path(IO::mbToWideStr(to)), error);
#else
			std::filesystem::rename(std::filesystem::path(from), std::filesystem::path(to), error);
#endif
			return !error;
		}

#ifdef _WIN32
		struct ParsedUrl
		{
			std::wstring host;
			std::wstring path;
			uint16_t port{ 443 };
			bool secure{ true };
			bool valid{ false };
		};

		ParsedUrl parseUrl(const std::string& url)
		{
			ParsedUrl result;
			std::string rest;
			if (url.rfind("https://", 0) == 0)
			{
				result.secure = true;
				result.port = 443;
				rest = url.substr(8);
			}
			else if (url.rfind("http://", 0) == 0)
			{
				result.secure = false;
				result.port = 80;
				rest = url.substr(7);
			}
			else
			{
				return result;
			}

			const size_t slash = rest.find('/');
			std::string hostPart = slash == std::string::npos ? rest : rest.substr(0, slash);
			const std::string pathPart = slash == std::string::npos ? "/" : rest.substr(slash);

			const size_t colon = hostPart.find(':');
			if (colon != std::string::npos)
			{
				result.port = static_cast<uint16_t>(std::atoi(hostPart.substr(colon + 1).c_str()));
				hostPart = hostPart.substr(0, colon);
			}

			if (hostPart.empty())
				return result;

			result.host = IO::mbToWideStr(hostPart);
			result.path = IO::mbToWideStr(pathPart);
			result.valid = true;
			return result;
		}

		std::string resolveRedirect(const std::string& currentUrl, const std::string& location)
		{
			if (location.rfind("http://", 0) == 0 || location.rfind("https://", 0) == 0)
				return location;

			const size_t schemeEnd = currentUrl.find("://");
			if (schemeEnd == std::string::npos)
				return location;

			const size_t pathStart = currentUrl.find('/', schemeEnd + 3);
			const std::string origin = pathStart == std::string::npos ? currentUrl : currentUrl.substr(0, pathStart);
			if (!location.empty() && location.front() == '/')
				return origin + location;

			return origin + "/" + location;
		}

		bool httpGet(const std::string& url, const std::string& rangeBytes, std::vector<uint8_t>* body, const std::string& destFile, ImportProgress* progress, int& statusOut, std::string& error)
		{
			std::string currentUrl = url;

			for (int redirect = 0; redirect < 5; ++redirect)
			{
				const ParsedUrl parsed = parseUrl(currentUrl);
				if (!parsed.valid)
				{
					error = "Invalid URL";
					return false;
				}

				HINTERNET session = WinHttpOpen(L"MikuMikuWorld/1.0", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
				if (!session)
				{
					error = "WinHttpOpen failed";
					return false;
				}

				WinHttpSetTimeouts(session, 10000, 10000, 20000, 30000);

				HINTERNET connect = WinHttpConnect(session, parsed.host.c_str(), parsed.port, 0);
				HINTERNET request = connect
					? WinHttpOpenRequest(connect, L"GET", parsed.path.c_str(), nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, parsed.secure ? WINHTTP_FLAG_SECURE : 0)
					: nullptr;

				bool ok = false;
				bool redirected = false;
				std::string requestError;

				if (request)
				{
					std::wstring headers;
					if (!rangeBytes.empty())
						headers = L"Range: bytes=" + IO::mbToWideStr(rangeBytes) + L"\r\n";

					ok = WinHttpSendRequest(request,
						headers.empty() ? WINHTTP_NO_ADDITIONAL_HEADERS : headers.c_str(), (DWORD)headers.size(),
						WINHTTP_NO_REQUEST_DATA, 0, 0, 0) &&
						WinHttpReceiveResponse(request, nullptr);

					if (!ok)
					{
						requestError = IO::formatString("Request failed (error %lu)", GetLastError());
					}
					else
					{
						DWORD status = 0;
						DWORD statusSize = sizeof(status);
						WinHttpQueryHeaders(request, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX, &status, &statusSize, WINHTTP_NO_HEADER_INDEX);
						statusOut = (int)status;

						if (status == 301 || status == 302 || status == 303 || status == 307 || status == 308)
						{
							wchar_t location[4096]{};
							DWORD locationSize = sizeof(location);
							if (WinHttpQueryHeaders(request, WINHTTP_QUERY_LOCATION, WINHTTP_HEADER_NAME_BY_INDEX, location, &locationSize, WINHTTP_NO_HEADER_INDEX))
							{
								currentUrl = resolveRedirect(currentUrl, IO::wideStringToMb(location));
								redirected = true;
							}
							else
							{
								requestError = "Redirect without location";
							}
						}
						else if (status == 200 || status == 206)
						{
							wchar_t lengthBuffer[64]{};
							DWORD lengthSize = sizeof(lengthBuffer);
							if (WinHttpQueryHeaders(request, WINHTTP_QUERY_CONTENT_LENGTH, WINHTTP_HEADER_NAME_BY_INDEX, lengthBuffer, &lengthSize, WINHTTP_NO_HEADER_INDEX))
							{
								if (progress)
									progress->total.store((uint64_t)_wtoi64(lengthBuffer));
							}

							std::ofstream file;
							if (!destFile.empty())
							{
								file.open(std::filesystem::path(IO::mbToWideStr(destFile)), std::ios::binary | std::ios::trunc);
								if (!file)
								{
									requestError = "Cannot open the destination file";
									ok = false;
								}
							}

							uint64_t downloaded = 0;
							std::vector<uint8_t> buffer(65536);
							while (ok)
							{
								DWORD available = 0;
								if (!WinHttpQueryDataAvailable(request, &available))
								{
									requestError = IO::formatString("Read failed (error %lu)", GetLastError());
									ok = false;
									break;
								}

								if (available == 0)
									break;

								const DWORD toRead = std::min<DWORD>(available, (DWORD)buffer.size());
								DWORD read = 0;
								if (!WinHttpReadData(request, buffer.data(), toRead, &read))
								{
									requestError = IO::formatString("Read failed (error %lu)", GetLastError());
									ok = false;
									break;
								}

								if (read == 0)
									break;

								if (progress && progress->cancel.load())
								{
									requestError = "Cancelled";
									ok = false;
									break;
								}

								if (body)
									body->insert(body->end(), buffer.begin(), buffer.begin() + read);
								if (file.is_open())
									file.write((const char*)buffer.data(), (std::streamsize)read);

								downloaded += read;
								if (progress)
									progress->downloaded.store(downloaded);
							}

							if (file.is_open())
								file.close();
						}
						else
						{
							requestError = IO::formatString("HTTP %d", (int)status);
						}
					}

					WinHttpCloseHandle(request);
				}
				else
				{
					requestError = "Connection failed";
				}

				if (connect)
					WinHttpCloseHandle(connect);
				WinHttpCloseHandle(session);

				if (redirected)
					continue;

				if (ok && (statusOut == 200 || statusOut == 206))
					return true;

				if (!requestError.empty())
					error = requestError;
				if (statusOut == 200 || statusOut == 206)
					statusOut = 0;
				return false;
			}

			error = "Too many redirects";
			return false;
		}
#else
		bool httpGet(const std::string& url, const std::string& rangeBytes, std::vector<uint8_t>* body, const std::string& destFile, ImportProgress* progress, int& statusOut, std::string& error)
		{
			static std::atomic<int> tempCounter{ 0 };
			const bool useTemp = destFile.empty() || !body;
			std::string outputPath = destFile;
			if (outputPath.empty())
				outputPath = IO::formatString("%s/mmw_pjsk_moe_%d.tmp", std::filesystem::temp_directory_path().string().c_str(), tempCounter.fetch_add(1));

			std::string command = "/usr/bin/curl -fsSL --retry 2 --max-time 600 -o \"" + outputPath + "\"";
			if (!rangeBytes.empty())
				command += " -r " + rangeBytes;
			command += " \"" + url + "\"";

			const int rc = std::system(command.c_str());
			if (rc != 0)
			{
				removeFileQuiet(outputPath);
				error = "Download failed";
				return false;
			}

			statusOut = 200;
			if (body)
			{
				IO::File file(outputPath, IO::FileMode::ReadBinary);
				*body = file.readAllBytes();
				file.close();
				if (useTemp)
					removeFileQuiet(outputPath);
			}
			else if (progress)
			{
				std::error_code ec;
				const auto size = std::filesystem::file_size(std::filesystem::path(outputPath), ec);
				progress->total.store(ec ? 0 : (uint64_t)size);
				progress->downloaded.store(ec ? 0 : (uint64_t)size);
			}
			return true;
		}
#endif

		bool httpGetText(const std::string& url, std::string& out, std::string& error)
		{
			std::vector<uint8_t> body;
			int status = 0;
			if (!httpGet(url, "", &body, "", nullptr, status, error))
				return false;

			out.assign((const char*)body.data(), body.size());
			return true;
		}

		bool fetchMasterData(const std::string& server, const std::string& file, std::string& out, std::string& error)
		{
			std::string lastError;
			for (const char* domain : MASTER_DOMAINS)
			{
				const std::string url = IO::formatString("%s/%s/master/%s", domain, server.c_str(), file.c_str());
				std::string err;
				if (httpGetText(url, out, err))
					return true;
				lastError = err;
			}

			error = IO::formatString("%s: %s", file.c_str(), lastError.c_str());
			return false;
		}

		std::string getAssetUrl(const std::string& server, int domainIndex, const std::string& relativePath)
		{
			return IO::formatString("%s/sekai-%s-assets/%s", ASSET_DOMAINS[domainIndex], server.c_str(), relativePath.c_str());
		}

		bool probeAsset(const std::string& server, const std::string& relativePath)
		{
			for (const char* domain : ASSET_DOMAINS)
			{
				std::string error;
				int status = 0;
				std::vector<uint8_t> body;
				const std::string url = IO::formatString("%s/sekai-%s-assets/%s", domain, server.c_str(), relativePath.c_str());
				if (httpGet(url, "0-0", &body, "", nullptr, status, error) && (status == 200 || status == 206))
					return true;
			}

			return false;
		}

		// Downloads one asset into destPath. Existing files are reused from the cache.
		bool downloadAsset(const std::string& server, const std::string& relativePath, const std::string& destPath, ImportProgress* progress, std::string& error)
		{
			if (IO::File::exists(destPath))
			{
				if (progress)
				{
					progress->downloaded.store(0);
					progress->total.store(0);
				}
				return true;
			}

			std::string lastError;
			for (int i = 0; i < 2; ++i)
			{
				if (progress && progress->cancel.load())
				{
					error = "Cancelled";
					return false;
				}

				const std::string tmpPath = destPath + ".part";
				const std::string url = getAssetUrl(server, i, relativePath);
				int status = 0;
				std::string err;
				if (progress)
				{
					progress->downloaded.store(0);
					progress->total.store(0);
				}

				if (httpGet(url, "", nullptr, tmpPath, progress, status, err))
				{
					if (!renameFile(tmpPath, destPath))
					{
						removeFileQuiet(tmpPath);
						lastError = "Cannot save the downloaded file";
						continue;
					}
					return true;
				}

				removeFileQuiet(tmpPath);
				lastError = err;
				if (err == "Cancelled")
					break;
			}

			error = lastError;
			return false;
		}

		std::string jsonString(const nlohmann::json& object, const char* key)
		{
			if (!object.is_object())
				return {};
			const auto it = object.find(key);
			return it != object.end() && it->is_string() ? it->get<std::string>() : std::string();
		}

		int jsonInt(const nlohmann::json& object, const char* key, int fallback = 0)
		{
			if (!object.is_object())
				return fallback;
			const auto it = object.find(key);
			return it != object.end() && it->is_number() ? it->get<int>() : fallback;
		}

		float jsonFloat(const nlohmann::json& object, const char* key, float fallback = 0.0f)
		{
			if (!object.is_object())
				return fallback;
			const auto it = object.find(key);
			return it != object.end() && it->is_number() ? it->get<float>() : fallback;
		}

		std::string trimCopy(std::string str)
		{
			const auto notSpace = [](unsigned char c) { return !std::isspace(c); };
			str.erase(str.begin(), std::find_if(str.begin(), str.end(), notSpace));
			str.erase(std::find_if(str.rbegin(), str.rend(), notSpace).base(), str.end());
			return str;
		}

		bool isAsciiName(const std::string& str)
		{
			if (str.empty())
				return false;
			return std::all_of(str.begin(), str.end(), [](unsigned char c) { return c < 0x80 && std::isalpha(c) != 0; });
		}

		std::string formatGameCharacterName(const nlohmann::json& character, bool spaceBetweenNames)
		{
			const std::string firstName = trimCopy(jsonString(character, "firstName"));
			const std::string givenName = trimCopy(jsonString(character, "givenName"));
			if (firstName.empty())
				return givenName;
			if (givenName.empty())
				return firstName;

			// English names put the given name first ("Ichika Hoshino"); the other languages keep the family name first.
			if (spaceBetweenNames)
				return firstName + " " + givenName;
			if (isAsciiName(firstName) && isAsciiName(givenName))
				return givenName + " " + firstName;
			return firstName + givenName;
		}

		std::map<int, std::string> loadCharacterNames(const std::string& server, const char* file, bool gameCharacters)
		{
			std::map<int, std::string> names;
			std::string text;
			std::string error;
			if (!fetchMasterData(server, file, text, error))
				return names;

			try
			{
				const nlohmann::json parsed = nlohmann::json::parse(text);
				if (!parsed.is_array())
					return names;

				for (const auto& character : parsed)
				{
					const int id = jsonInt(character, "id");
					std::string name = gameCharacters
						? formatGameCharacterName(character, server == "kr")
						: trimCopy(jsonString(character, "name"));
					if (id > 0 && !name.empty())
						names[id] = std::move(name);
				}
			}
			catch (const std::exception&)
			{
				names.clear();
			}

			return names;
		}
	}

	bool MusicInfo::hasCategory(const char* name) const
	{
		return std::any_of(categories.begin(), categories.end(), [name](const std::string& category) { return category == name; });
	}

	std::string MusicInfo::getArtist() const
	{
		if (!composer.empty())
			return composer;
		if (!arranger.empty())
			return arranger;
		return lyricist;
	}

	bool loadServerData(const std::string& server, ServerData& out, std::string& error)
	{
		using json = nlohmann::json;

		std::string musicsText;
		std::string vocalsText;
		std::string difficultiesText;
		if (!fetchMasterData(server, "musics.json", musicsText, error))
			return false;
		if (!fetchMasterData(server, "musicVocals.json", vocalsText, error))
			return false;
		if (!fetchMasterData(server, "musicDifficulties.json", difficultiesText, error))
			return false;

		// JP master data keeps categories in a separate file; the other servers put them inside musics.json.
		std::string categoriesText;
		std::string categoriesError;
		const bool hasCategoriesFile = server == "jp" && fetchMasterData(server, "musicCategories.json", categoriesText, categoriesError);

		// Collaboration labels are optional. When the file is missing, songs have no label.
		std::string collaborationsText;
		std::string collaborationsError;
		const bool hasCollaborationsFile = fetchMasterData(server, "musicCollaborations.json", collaborationsText, collaborationsError);

		// Character names are resolved from each vocal's characters list. These files are optional:
		// when they are missing, vocals fall back to their captions.
		const std::map<int, std::string> gameCharacterNames = loadCharacterNames(server, "gameCharacters.json", true);
		const std::map<int, std::string> outsideCharacterNames = loadCharacterNames(server, "outsideCharacters.json", false);

		try
		{
			const json musicsJson = json::parse(musicsText);
			const json vocalsJson = json::parse(vocalsText);
			const json difficultiesJson = json::parse(difficultiesText);
			if (!musicsJson.is_array() || !vocalsJson.is_array() || !difficultiesJson.is_array())
			{
				error = "Unexpected master data format";
				return false;
			}

			std::map<int, std::string> collaborationLabels;
			if (hasCollaborationsFile)
			{
				const json collaborationsJson = json::parse(collaborationsText);
				if (collaborationsJson.is_array())
				{
					for (const auto& collaboration : collaborationsJson)
					{
						const int id = jsonInt(collaboration, "id");
						std::string label = jsonString(collaboration, "label");
						if (id > 0 && !label.empty())
							collaborationLabels[id] = std::move(label);
					}
				}
			}

			ServerData data;
			data.musics.reserve(musicsJson.size());
			for (const auto& m : musicsJson)
			{
				MusicInfo music;
				music.id = jsonInt(m, "id");
				music.title = jsonString(m, "title");
				music.composer = jsonString(m, "composer");
				music.lyricist = jsonString(m, "lyricist");
				music.arranger = jsonString(m, "arranger");
				const auto collaborationIt = collaborationLabels.find(jsonInt(m, "musicCollaborationId"));
				if (collaborationIt != collaborationLabels.end())
					music.collaborationLabel = collaborationIt->second;
				music.assetbundleName = jsonString(m, "assetbundleName");
				music.fillerSec = jsonFloat(m, "fillerSec", 0.0f);
				if (music.id <= 0 || music.title.empty())
					continue;

				const auto categoriesIt = m.find("categories");
				if (categoriesIt != m.end() && categoriesIt->is_array())
				{
					for (const auto& category : *categoriesIt)
					{
						if (category.is_string())
							music.categories.push_back(category.get<std::string>());
						else if (category.is_object())
						{
							std::string name = jsonString(category, "musicCategoryName");
							if (!name.empty())
								music.categories.push_back(std::move(name));
						}
					}
				}

				data.musics.push_back(std::move(music));
			}

			if (hasCategoriesFile)
			{
				const json categoriesJson = json::parse(categoriesText);
				if (categoriesJson.is_array())
				{
					std::map<int, std::vector<std::string>> categoriesByMusic;
					for (const auto& category : categoriesJson)
					{
						const int musicId = jsonInt(category, "musicId");
						std::string name = jsonString(category, "musicCategoryName");
						if (musicId > 0 && !name.empty())
							categoriesByMusic[musicId].push_back(std::move(name));
					}

					for (auto& music : data.musics)
					{
						const auto it = categoriesByMusic.find(music.id);
						if (it == categoriesByMusic.end())
							continue;

						for (const auto& name : it->second)
						{
							if (!music.hasCategory(name.c_str()))
								music.categories.push_back(name);
						}
					}
				}
			}

			data.vocals.reserve(vocalsJson.size());
			for (const auto& v : vocalsJson)
			{
				VocalInfo vocal;
				vocal.id = jsonInt(v, "id");
				vocal.musicId = jsonInt(v, "musicId");
				vocal.seq = jsonInt(v, "seq");
				vocal.musicVocalType = jsonString(v, "musicVocalType");
				vocal.caption = jsonString(v, "caption");
				vocal.assetbundleName = jsonString(v, "assetbundleName");

				const auto charactersIt = v.find("characters");
				if (charactersIt != v.end() && charactersIt->is_array())
				{
					std::vector<std::pair<int, std::string>> singerNames;
					for (const auto& character : *charactersIt)
					{
						const std::string type = jsonString(character, "characterType");
						const int characterId = jsonInt(character, "characterId");
						const int characterSeq = jsonInt(character, "seq");

						const std::map<int, std::string>* lookup = nullptr;
						if (type == "game_character")
							lookup = &gameCharacterNames;
						else if (type == "outside_character")
							lookup = &outsideCharacterNames;
						if (!lookup)
							continue;

						const auto nameIt = lookup->find(characterId);
						if (nameIt != lookup->end() && !nameIt->second.empty())
							singerNames.emplace_back(characterSeq, nameIt->second);
					}

					std::stable_sort(singerNames.begin(), singerNames.end(), [](const auto& left, const auto& right) { return left.first < right.first; });
					for (auto& entry : singerNames)
					{
						if (std::find(vocal.singers.begin(), vocal.singers.end(), entry.second) == vocal.singers.end())
							vocal.singers.push_back(std::move(entry.second));
					}
				}

				if (vocal.musicId > 0 && !vocal.assetbundleName.empty())
					data.vocals.push_back(std::move(vocal));
			}

			data.difficulties.reserve(difficultiesJson.size());
			for (const auto& d : difficultiesJson)
			{
				DifficultyInfo difficulty;
				difficulty.musicId = jsonInt(d, "musicId");
				difficulty.musicDifficulty = jsonString(d, "musicDifficulty");
				difficulty.playLevel = jsonInt(d, "playLevel");
				difficulty.totalNoteCount = jsonInt(d, "totalNoteCount");
				if (difficulty.musicId > 0 && !difficulty.musicDifficulty.empty())
					data.difficulties.push_back(std::move(difficulty));
			}

			out = std::move(data);
			return true;
		}
		catch (const std::exception& err)
		{
			error = err.what();
			return false;
		}
	}

	const MusicInfo* findMusic(const ServerData& data, int musicId)
	{
		for (const auto& music : data.musics)
		{
			if (music.id == musicId)
				return &music;
		}
		return nullptr;
	}

	std::vector<const DifficultyInfo*> getDifficulties(const ServerData& data, int musicId)
	{
		static const char* const order[] = { "easy", "normal", "hard", "expert", "master", "append" };
		auto rankOf = [&](const std::string& difficulty)
		{
			for (int i = 0; i < 6; ++i)
			{
				if (difficulty == order[i])
					return i;
			}
			return 6;
		};

		std::vector<const DifficultyInfo*> result;
		for (const auto& difficulty : data.difficulties)
		{
			if (difficulty.musicId == musicId)
				result.push_back(&difficulty);
		}

		std::stable_sort(result.begin(), result.end(), [&](const DifficultyInfo* left, const DifficultyInfo* right)
		{
			return rankOf(left->musicDifficulty) < rankOf(right->musicDifficulty);
		});

		return result;
	}

	std::string VocalInfo::getSingerText() const
	{
		if (musicVocalType == "instrumental")
			return {};

		std::string result;
		for (const auto& singer : singers)
		{
			if (!result.empty())
				result += ", ";
			result += singer;
		}
		return result;
	}

	std::string VocalInfo::getLabel() const
	{
		const std::string singerText = getSingerText();
		if (caption.empty())
			return singerText;
		if (singerText.empty())
			return caption;
		return IO::formatString("%s - %s", caption.c_str(), singerText.c_str());
	}

	std::string VocalInfo::getVocalMetadata() const
	{
		const std::string singerText = getSingerText();
		return singerText.empty() ? caption : singerText;
	}

	std::vector<const VocalInfo*> getVocals(const ServerData& data, int musicId)
	{
		std::vector<const VocalInfo*> result;
		for (const auto& vocal : data.vocals)
		{
			if (vocal.musicId == musicId)
				result.push_back(&vocal);
		}

		std::stable_sort(result.begin(), result.end(), [](const VocalInfo* left, const VocalInfo* right)
		{
			return left->seq < right->seq;
		});

		return result;
	}

	const VocalInfo* findVocal(const ServerData& data, int vocalId)
	{
		for (const auto& vocal : data.vocals)
		{
			if (vocal.id == vocalId)
				return &vocal;
		}
		return nullptr;
	}

	const VocalInfo* getPrimaryVocal(const ServerData& data, int musicId)
	{
		const std::vector<const VocalInfo*> vocals = getVocals(data, musicId);
		return vocals.empty() ? nullptr : vocals.front();
	}

	ImportResult importChart(const ImportRequest& request, const std::shared_ptr<ImportProgress>& progress)
	{
		ImportResult result;
		const MusicInfo& music = request.music;

		const std::string paddedId = IO::formatString("%04d", music.id);
		const std::string directory = IO::formatString("%s%s/%d/", request.outputDir.c_str(), request.server.c_str(), music.id);
		if (!ensureDirectory(directory))
		{
			result.error = "Cannot create the download directory";
			return result;
		}

		auto cancelled = [&]() { return progress && progress->cancel.load(); };
		std::string error;

		// Chart (SUS)
		if (progress)
			progress->stage.store(0);

		const std::string chartPath = directory + "chart_" + request.difficulty + ".sus";
		const std::string chartPathRelative = IO::formatString("music/music_score/%s_01/%s.txt", paddedId.c_str(), request.difficulty.c_str());
		if (!downloadAsset(request.server, chartPathRelative, chartPath, progress.get(), error))
		{
			result.error = "chart: " + error;
			return result;
		}
		if (cancelled())
		{
			result.error = "Cancelled";
			return result;
		}

		// Music
		if (progress)
			progress->stage.store(1);

		std::string audioPath;
		if (request.hasVocal && !request.vocal.assetbundleName.empty())
		{
			const std::string bundle = request.vocal.assetbundleName;
			audioPath = directory + "music_" + bundle + ".mp3";
			const std::string relativePath = IO::formatString("music/long/%s/%s.mp3", bundle.c_str(), bundle.c_str());
			if (!downloadAsset(request.server, relativePath, audioPath, progress.get(), error))
			{
				result.error = "music: " + error;
				return result;
			}
		}
		else
		{
			result.warnings.push_back("No vocal version is available for this song.");
		}
		if (cancelled())
		{
			result.error = "Cancelled";
			return result;
		}

		// Jacket
		if (progress)
			progress->stage.store(2);

		std::string jacketPath;
		if (!music.assetbundleName.empty())
		{
			const std::string bundle = music.assetbundleName;
			const std::string path = directory + "jacket_" + bundle + ".png";
			const std::string relativePath = IO::formatString("music/jacket/%s/%s.png", bundle.c_str(), bundle.c_str());
			if (downloadAsset(request.server, relativePath, path, progress.get(), error))
				jacketPath = path;
			else if (cancelled())
			{
				result.error = "Cancelled";
				return result;
			}
			else
			{
				result.warnings.push_back("jacket: " + error);
			}
		}
		if (cancelled())
		{
			result.error = "Cancelled";
			return result;
		}

		// 2DMV or original MV
		if (progress)
			progress->stage.store(3);

		std::string videoPath;
		if (music.hasMusicVideo())
		{
			const std::string path = directory + "2dmv_" + paddedId + ".mp4";

			// A 2DMV lives in the sekai_mv folder; an original MV lives in the original_mv folder.
			// Songs with both prefer the 2DMV and fall back to the original MV.
			std::vector<std::string> relativePaths;
			if (music.has2DMV())
				relativePaths.push_back(IO::formatString("live/2dmode/sekai_mv/%s/%s.mp4", paddedId.c_str(), paddedId.c_str()));
			if (music.hasOriginalMV())
				relativePaths.push_back(IO::formatString("live/2dmode/original_mv/%s/%s.mp4", paddedId.c_str(), paddedId.c_str()));

			if (IO::File::exists(path))
			{
				videoPath = path;
			}
			else
			{
				for (const std::string& relativePath : relativePaths)
				{
					error.clear();
					if (probeAsset(request.server, relativePath) && downloadAsset(request.server, relativePath, path, progress.get(), error))
					{
						videoPath = path;
						break;
					}
					if (cancelled())
						break;
				}

				if (videoPath.empty() && cancelled())
				{
					result.error = "Cancelled";
					return result;
				}
				if (videoPath.empty() && !error.empty())
				{
					result.warnings.push_back("2DMV: " + error);
				}
			}
		}
		if (cancelled())
		{
			result.error = "Cancelled";
			return result;
		}

		// Parse the chart
		if (progress)
			progress->stage.store(4);

		Score score;
		try
		{
			score = SusSerializer().deserialize(chartPath);
		}
		catch (const std::exception& err)
		{
			result.error = std::string("chart parse: ") + err.what();
			return result;
		}

		// The delay (fillerSec) is the lead-in at the start of the music and 2DMV files. The music offset is
		// negative so the editor skips that filler and starts the chart at the beginning of the song content.
		// MikuMikuWorld adds the music offset to the 2DMV as well, and the 2DMV has the same lead-in,
		// so its own offset stays 0.
		const float delayMs = music.fillerSec * 1000.0f;
		const bool hasVideo = !videoPath.empty();

		score.metadata.title = music.title;
		score.metadata.artist = music.getArtist();
		score.metadata.author = "Project SEKAI";
		score.metadata.composer = music.composer;
		score.metadata.arranger = music.arranger;
		score.metadata.lyricist = music.lyricist;
		score.metadata.vocal = request.hasVocal ? request.vocal.getVocalMetadata() : std::string();
		score.metadata.collaborationLabel = music.collaborationLabel;
		score.metadata.difficulty = normalizeDifficulty(request.difficulty);
		score.metadata.musicFile = audioPath;
		score.metadata.jacketFile = jacketPath;
		score.metadata.musicOffset = -delayMs;
		score.metadata.musicId = music.id;
		score.metadata.musicVideoFile = videoPath;
		score.metadata.musicVideoOffset = 0.0f;

		result.score = std::move(score);
		result.hasVideo = hasVideo;
		result.label = IO::formatString("%s [%s]", music.title.c_str(), toUpperCopy(request.difficulty).c_str());
		result.ok = true;
		if (progress)
			progress->stage.store(5);
		return result;
	}

	bool loadCardThumbnails(const std::string& server, std::vector<std::string>& out, std::string& error)
	{
		std::string lastError;
		for (const char* domain : ASSET_DOMAINS)
		{
			const std::string url = IO::formatString("%s/sekai-%s-assets/thumbnail/chara/?view=storage", domain, server.c_str());
			std::string text;
			std::string err;
			if (!httpGetText(url, text, err))
			{
				lastError = err;
				continue;
			}

			try
			{
				const nlohmann::json parsed = nlohmann::json::parse(text);
				std::vector<std::string> names;
				const auto filesIt = parsed.find("files");
				if (filesIt != parsed.end() && filesIt->is_array())
				{
					names.reserve(filesIt->size());
					for (const auto& file : *filesIt)
					{
						const std::string name = jsonString(file, "name");
						if (name.size() <= 4 || name.compare(name.size() - 4, 4, ".png") != 0)
							continue;
						if (name.find('/') != std::string::npos || name.find('\\') != std::string::npos)
							continue;
						names.push_back(name);
					}
				}

				if (names.empty())
				{
					lastError = "Thumbnail list is empty";
					continue;
				}

				std::sort(names.begin(), names.end());
				out = std::move(names);
				return true;
			}
			catch (const std::exception& err)
			{
				lastError = err.what();
			}
		}

		error = IO::formatString("thumbnail/chara: %s", lastError.c_str());
		return false;
	}

	bool downloadCardThumbnail(const std::string& server, const std::string& fileName, const std::string& destPath, std::string& error)
	{
		if (IO::File::exists(destPath))
			return true;

		if (fileName.empty() || fileName.find('/') != std::string::npos || fileName.find('\\') != std::string::npos ||
			fileName.find("..") != std::string::npos)
		{
			error = "Invalid thumbnail file name";
			return false;
		}

		const size_t separator = destPath.find_last_of("/\\");
		if (separator != std::string::npos && !ensureDirectory(destPath.substr(0, separator)))
		{
			error = "Cannot create the download directory";
			return false;
		}

		const std::string relativePath = "thumbnail/chara/" + fileName;
		std::string lastError;
		for (int i = 0; i < 2; ++i)
		{
			const std::string url = getAssetUrl(server, i, relativePath);
			const std::string tmpPath = destPath + ".part";
			int status = 0;
			std::string err;
			if (httpGet(url, "", nullptr, tmpPath, nullptr, status, err))
			{
				if (renameFile(tmpPath, destPath))
					return true;

				removeFileQuiet(tmpPath);
				lastError = "Cannot save the downloaded file";
				continue;
			}

			removeFileQuiet(tmpPath);
			lastError = err;
		}

		error = lastError;
		return false;
	}
}
