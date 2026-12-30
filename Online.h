#pragma once
// Networking for online places (WinHTTP). No G3D in here.
#include <string>
#include <vector>

namespace Online
{
	std::string exeFolder();
	bool hasServer();
	// path starts with "/". Returns true on HTTP 200.
	bool request(const wchar_t* method, const std::string& path, const std::wstring& headers,
		const std::string& body, std::string& reply);
	std::string urlEncode(const std::string& s);

	bool connect(const std::string& path);	// open the room websocket
	void disconnect();
	void send(const std::string& message);
	// Messages received since the last call. "closed" means the link dropped.
	std::vector<std::string> poll();
}
