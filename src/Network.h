// Network.h: the login server list, connecting, and the packets' framing and XTEA encryption (Network.cpp).
//
// The data is TNetwork's, which TClient owns (Client.h); a caller that holds no reference to it calls Network()
// (Client.cpp).

#pragma once

#include "common.h"
#include "Events.h"
#include "TXTEA.h"
#include "Utils.h"
#include "compat/span.h"
#include "platform/Socket.h"
#include "platform/Window.h"
#include "types/FixedString.h"
#include <array>
#include <cstddef>
#include <cstdint>
#include <string>

inline constexpr int NUMBEROFSERVER = 4;

// Error codes besides the WinSock ones.
inline constexpr int ERROR_LOGINSERVER_OVERLOADED = 200001;
inline constexpr int ERROR_DISCONNECTED = 200002;

// The message the original's NetworkWindow got when ResolveHostname's lookup was done (WM_USER + 1): a number, so that
// Network.cpp needs no Windows header. The platform's lookup reports to SdlFrame.cpp's HostResolved instead of sending
// it.
inline constexpr unsigned int HOSTNAME_RESOLVED_MESSAGE = 0x0400 + 1;

// The size of the buffer GetErrorMessage writes into: every caller passes new char[1024].
inline constexpr std::size_t ERROR_MESSAGE_SIZE = 1024;

struct TServer {
	TFixedString<100> Address;
	int Port;
	bool Available; // false after a failed attempt
	bool Resolved;  // Address is a numeric IP address
	int ErrorCode;  // last error for this server
};

// Patella-Plus: the login server as the player or the build names it, never the IP address that was looked up.
struct TServerName {
	std::string Host;
	int Port;
};

namespace patella {

class TPreferences;

// What Network.cpp calls in the files above it: Status.cpp's connection state and the active character's address
// (TCommunication's session), and the message queue (TGUI's). TNetwork reaches them only through this, so that it does
// not depend on those files; the functions are TSession's and TInteraction's of the same names (Status.h), which
// Client.cpp's adapter calls.
class TNetworkSession {
public:
	TNetworkSession() = default;
	TNetworkSession(const TNetworkSession &) = delete;
	TNetworkSession &operator=(const TNetworkSession &) = delete;
	TNetworkSession(TNetworkSession &&) = delete;
	TNetworkSession &operator=(TNetworkSession &&) = delete;
	virtual void SetConnectionState(int State) = 0;
	virtual int GetConnectionState() = 0;
	virtual int GetActiveCharacter() = 0;
	virtual const char *GetCharacterIPAddress(int Number) = 0;
	virtual int GetCharacterPort(int Number) = 0;
	virtual void AddMessage(int Type, std::intptr_t Param1, std::intptr_t Param2) = 0;

protected:
	~TNetworkSession() = default;
};

// Network.cpp's data and functions: the globals of the original, with Control.cpp's ReconnectTimeout and Reconnect and
// MainFrm.cpp's PacketHeader, are the members, with the same initial values (the others 0), and the functions the
// members of the same names. Of the data three members are public: Control.cpp reads and writes Reconnect and
// ReconnectTimeout, SdlFrame.cpp and Player.cpp PacketHeader.
//
// The socket and the name resolution are the platform's ISocket (platform/Socket.h), which TNetwork takes in its
// constructor; the connection's events come to it as ISocketEvents (OnConnect, OnReceive, OnClose).
class TNetwork final : public platform::ISocketEvents {
public:
	TNetwork(TPreferences &PreferencesRef, TNetworkSession &SessionRef, platform::ISocket &SocketsRef);
	TNetwork(const TNetwork &) = delete;
	TNetwork &operator=(const TNetwork &) = delete;
	TNetwork(TNetwork &&) = delete;
	TNetwork &operator=(TNetwork &&) = delete;
	~TNetwork() = default;

	void InitServerList();
	void SetTestServerPort(int Port);
	void ResetServerAvailability();
	void SetConnectionTimeout(int Timeout);
	void SetWindow(platform::TWindowHandle Window);
	void SetTestServerAddress(const char *Address);
	void SetServerError(int errorcode);
	void SetServerIPAddress(const char *ipaddress);
	bool GetCurrentServer(TServer **Server);
	[[nodiscard]] TServerName LoginServerName() const;
	int GetServerErrorCode();

	void BeginCommand(int CommandType);
	void SendByte(uint8 Data);
	void SendWord(uint16 Data);
	void SendQuad(uint32 Data);
	void SendString(const char *Text);
	void SendBytes(TSpan<const uint8> Bytes);
	void SendCommand(bool Encrypt);

	void PrepareNextPacket();
	int GetNextCommand();
	uint8 GetByte();
	uint16 GetWord();
	uint32 GetQuad();
	void GetString(TSpan<char> Text);
	char *GetString();

	void CheckConnectionTimeout();
	void GetErrorMessage(TSpan<char, ERROR_MESSAGE_SIZE> MessageBuffer, int ErrorCode, int ErrorType);
	bool ResolveHostname(const char *Hostname);
	[[nodiscard]] const char *GetResolvedIPAddress() const;
	[[nodiscard]] int GetPing() const { return Sockets.Ping(Socket); } // Patella-Plus: milliseconds; negative: not known
	int CreateSocket();
	int ConnectSocket(const char *IPAddress, int Port, bool SetTimeout);
	void SetSymmetricKey(const uint8 *Key);
	void Disconnect(bool force);
	void ConnectToLoginServer();
	void ConnectToGameServer();
	void ShutdownConnection() const;
	void Init(void (*ConnectHandler)(), void (*ReceiveHandler)(), void (*CloseHandler)());
	void Exit();

	// The socket's events: TSocket's OnConnect, OnReceive and OnClose call these.
	void OnConnect(int ErrorCode) override;
	void OnReceive(platform::TSocket &Receiver, int ErrorCode) override;
	void OnClose() override;

private:
	int HostnameResolveBufferSize = platform::HostEntrySize; // initialised to 0x400 (MAXGETHOSTSTRUCT)

public:
	int ReconnectTimeout{};               // Control.cpp's: GetMilliseconds time
	bool Reconnect{};                     // Control.cpp's: set by event 0x3f
	std::array<uint8, 16> PacketHeader{}; // the first bytes of the last packet

private:
	int CurrentServer{};
	TServer TestServer{};
	std::array<TServer, NUMBEROFSERVER> Servers{};
	void *HostnameRequest{};       // ResolveHostname's request (a HANDLE)
	char *HostnameResolveBuffer{}; // the host's entry, filled by the lookup
	int ReceiveDataSize{};         // bytes in ReceiveData
	int ReceivePacketEnd{};        // end of the complete packets
	int ReceiveRead{};             // start of the next unread packet
	// A frame whose inner length runs past it is dropped in PrepareNextPacket, so ReceiveBuffer's reads stay inside the
	// frame: Tibia.exe read on past ReceiveData, into SendData.
	// Patella-Plus: the original's 0x4000 bytes are too few for a map of 10.98; every frame fits now, whose length is a word.
	std::array<uint8, 0x10008> ReceiveData{};
	std::array<uint8, 0x800> SendData{};
	platform::TWindowHandle NetworkWindow{}; // the window the lookup is started for
	void (*CloseCallback)(){};
	void (*ReceiveCallback)(){};
	void (*ConnectCallback)(){};
	platform::TSocket *Socket{}; // the platform's connection
	int TimeoutCounter{};
	int TimeoutLimit{}; // in CheckConnectionTimeout calls
	TWriteBuffer SendBuffer{SendData};
	TReadBuffer ReceiveBuffer{{ReceiveData.data(), 0}};
	TXTEA SymmetricKey;
	int RecursionProtection{};

	// Not the original's (deliberate differences): a server frame the client cannot use is dropped, a warn line goes to
	// the developer log, and the connection goes on with the next frame. ReceiveSkip: the bytes still to come of a
	// frame too large for ReceiveData (OnReceive reads and drops them).
	int ReceiveSkip{};

	void DropFrame(int FrameEnd);
	void ApplyServerOverride();
	void SendCommand860(bool Encrypt);    // Patella-Plus: 8.60's framing (HasChecksum)
	bool PrepareFrame860(int PacketSize); // Patella-Plus: the same

	TPreferences &Preferences;
	TNetworkSession &Session;
	platform::ISocket &Sockets;

	// Their sizes are byte counts: InitServerList clears Servers and PrepareNextPacket the header with a memset,
	// OnReceive receives into what is left of ReceiveData.
	static_assert(sizeof(Servers) == NUMBEROFSERVER * sizeof(TServer) && sizeof(ReceiveData) == 0x10008
			&& sizeof(PacketHeader) == 16,
		"Network.cpp's arrays");
};

} // namespace patella

// The one client's network (Client.cpp).
patella::TNetwork &Network();
