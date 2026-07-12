#pragma once

#include <string>
#include <string_view>
#include <format>
#include <random>
#include <sstream>
#include <optional>
#include <tuple>

#include <Json.h>

#include "Common.h"
#include "HttpClient.h"
#include "UtilString.hpp"
#include "CryptoKit.h"
#include "TimeStamp.hpp"
#include "CreateUUID.hpp"
#include "UrlQuery.hpp"

enum class QRCodeState : uint8_t
{
    Init = 0,
    Scanned = 1,
    Confirmed = 2,
    Expired = 3
};

constinit const std::string_view mihoyobbs_salt{ "oqrJbPCoFhWhFBNDvVRuldbrbiVxyWsP" };
constinit const std::string_view mihoyobbs_salt_web{ "zZDfHqEcwTqvvKDmqRcHyqqurxGgLfBV" };

constinit const std::string_view mihoyobbs_salt_x4{ "xV8v4Qu54lUKrEYFZkJhB8cuOh9Asafs" };
constinit const std::string_view mihoyobbs_salt_x6{ "t0qEgfub6cvueAPgR5m9aQWWVciEer7v" };

constinit const std::string_view mihoyobbs_version{ "2.75.2" };

static const std::string device_id{ CreateUUID::CreateUUID4() };

[[nodiscard]] inline std::string DataSignAlgorithmVersionGen1()
{
    return "";
}

[[nodiscard]] inline std::string DataSignAlgorithmVersionGen2(const std::string_view body, const std::string_view query)
{
    const std::string time_now{ std::to_string(GetUnixTimeStampSeconds()) };
    std::random_device rd{};
    std::mt19937 gen{ rd() };
    int lower_bound{ 100001 };
    int upper_bound{ 200000 };
    std::uniform_int_distribution<int> dist(lower_bound, upper_bound);
    const std::string rand{ std::to_string(dist(gen)) };
    std::string m{ "salt=" + std::string(mihoyobbs_salt_x6) + "&t=" + time_now + "&r=" + rand + "&b=" + std::string(body) + "&q=" + std::string(query) };
    return time_now + "," + rand + "," + Md5(m);
}

inline std::map<std::string, std::string> GetRequestHeader()
{
    static const std::map<std::string, std::string> header{
        { "User-Agent", "Mozilla/5.0 (Windows NT 10.0; Win64; x64) miHoYoBBS/2.76.1" },
        { "Accept", "application/json" },
        { "x-rpc-app_id", "bll8iq97cem8" },
        { "x-rpc-app_version", "2.76.1" },
        { "x-rpc-client_type", "2" },
        { "x-rpc-device_id", device_id },
        { "x-rpc-device_name", "" },
        { "x-rpc-game_biz", "bbs_cn" },
        { "x-rpc-sdk_version", "2.16.0" }

    };
    return header;
}

static GameType loginType{ GameType::TearsOfThemis };
static std::string loginQrcodeTicket{};

inline std::map<std::string, std::string> GetPassportQRCodeHeader(const std::string_view appId)
{
    return {
        { "Content-Type", "application/json" },
        { "x-rpc-app_id", std::string(appId) },
        { "x-rpc-device_id", device_id }
    };
}

inline std::string GetLoginQrcodeUrl(const GameType type = loginType)
{
    (void)type;
    HttpClient h;
    std::string res;
    loginQrcodeTicket.clear();
    if (!h.PostRequest(res, mhy_passport_create_qr_login, "", GetPassportQRCodeHeader("dw9y09jqjpxc")))
    {
        return {};
    }

    json::Json j;
    j.parse(res);
    if (static_cast<int>(j["retcode"]) != 0)
    {
        return {};
    }

    loginQrcodeTicket = static_cast<std::string>(j["data"]["ticket"]);
    std::string qrcodeUrl{ static_cast<std::string>(j["data"]["url"]) };
    replace0026WithAmpersand(qrcodeUrl);
    return qrcodeUrl;
}

inline const std::string& GetLoginQrcodeTicket()
{
    return loginQrcodeTicket;
}

inline auto GetQRCodeState(
    const std::string_view ticket,
    const GameType type = loginType)
{
    (void)type;
    struct
    {
        enum
        {
            Init = 0,
            Scanned = 1,
            Confirmed = 2,
            Expired = 3
        } StateType{ Expired };
        int retcode{};
        std::string uid{};
        std::string token{};
        std::string mid{};
    } result{};

    if (ticket.empty())
    {
        return result;
    }

    HttpClient h;
    std::string res;
    const std::string body{ std::format(R"({{"ticket":"{}"}})", ticket) };
    if (!h.PostRequest(res, mhy_passport_query_qr_login_status, body, GetPassportQRCodeHeader("dw9y09jqjpxc")))
    {
        return result;
    }

    json::Json j;
    j.parse(res);
    result.retcode = static_cast<int>(j["retcode"]);
    if (result.retcode != 0)
    {
        return result;
    }

    const std::string status{ static_cast<std::string>(j["data"]["status"]) };
    if (status == "Created" || status == "Init")
    {
        result.StateType = result.Init;
    }
    else if (status == "Scanned")
    {
        result.StateType = result.Scanned;
    }
    else if (status == "Confirmed")
    {
        result.token = static_cast<std::string>(j["data"]["tokens"][0]["token"]);
        result.mid = static_cast<std::string>(j["data"]["user_info"]["mid"]);
        result.uid = static_cast<std::string>(j["data"]["user_info"]["aid"]);
        result.StateType = result.Confirmed;
    }
    return result;
}

inline std::string getMysUserName(const std::string_view uid)
{
    std::string re;
    HttpClient h;
    h.GetRequest(re, std::format("{}?uid={}", mhy_mys_uesrinfo, uid).c_str());
    json::Json j;
    j.parse(re);
    re = j["data"]["user_info"]["nickname"];
    return re;
}

inline auto getStokenByGameToken(const std::string_view uid, const std::string_view game_token)
    -> std::optional<std::tuple<std::string, std::string>>
{
    static std::map<std::string, std::string> headers = {
        { "x-rpc-app_id", "bll8iq97cem8" },
        { "Referer", "https://app.mihoyo.com" },
        { "User-Agent", "Mozilla/5.0 (Linux; Android 12; LIO-AN00 Build/TKQ1.220829.002; wv) AppleWebKit/537.36 (KHTML, like Gecko) "
                        "Version/4.0 Chrome/103.0.5060.129 Mobile Safari/537.36 miHoYoBBS/2.67.1" }
    };
    std::string re;
    HttpClient h;
    h.PostRequest(re, mhy_takumi_game_token_stoken,
                  std::format("{{\"account_id\":{},\"game_token\":\"{}\"}}", uid, game_token),
                  headers);
    re = UTF8_To_string(re);
    json::Json j;
    j.parse(re);
    if (static_cast<int>(j["retcode"]) == 0)
    {
        return std::make_optional(std::make_tuple(std::move(static_cast<std::string>(j["data"]["user_info"]["mid"])),
                                                  std::move(static_cast<std::string>(j["data"]["token"]["token"]))));
    }
    else
    {
        return std::nullopt;
    }
}

inline auto GetGameTokenByStoken(const std::string_view stoken, const std::string_view mid)
    -> std::optional<std::string>
{
    auto requestByCookie = [&](const std::string_view tokenName) -> std::optional<std::string> {
        HttpClient client;
        std::string response;
        const std::map<std::string, std::string> headers{
            { "Cookie", std::string(tokenName) + "=" + std::string(stoken) + "; mid=" + std::string(mid) }
        };
        if (!client.GetRequest(response, mhy_takumi_game_token, headers))
        {
            return std::nullopt;
        }
        json::Json j;
        j.parse(UTF8_To_string(response));
        if (static_cast<int>(j["retcode"]) == 0)
        {
            return std::make_optional(static_cast<std::string>(j["data"]["game_token"]));
        }
        return std::nullopt;
    };

    if (stoken.starts_with("v2_"))
    {
        if (auto result = requestByCookie("stoken_v2"); result.has_value())
        {
            return result;
        }
    }
    if (auto result = requestByCookie("stoken"); result.has_value())
    {
        return result;
    }

    HttpClient client;
    std::map<std::string, std::string> params{
        { "stoken", stoken.data() },
        { "mid", mid.data() },
    };
    std::string response;
    if (!client.GetRequest(response, std::format("{}?{}", mhy_takumi_game_token, HttpClient::MapToQueryString(params)).c_str()))
    {
        return std::nullopt;
    }
    json::Json j;
    j.parse(UTF8_To_string(response));
    if (static_cast<int>(j["retcode"]) == 0)
    {
        return std::make_optional(static_cast<std::string>(j["data"]["game_token"]));
    }
    return std::nullopt;
}

inline bool CheckStokenValid(const std::string_view stoken, const std::string_view mid)
{
    if (stoken.empty() || mid.empty())
    {
        return false;
    }

    HttpClient client;
    std::string response;
    const std::map<std::string, std::string> headers{
        { "Accept", "application/json" },
        { "Cookie", "stoken=" + std::string(stoken) + ";mid=" + std::string(mid) }
    };
    if (!client.GetRequest(response, mhy_takumi_cookie_account_info, headers))
    {
        return false;
    }
    json::Json j;
    j.parse(UTF8_To_string(response));
    return static_cast<int>(j["retcode"]) == 0;
}

inline std::string Encrypt(const std::string_view source)
{
    static constinit const char* PublicKey{
        "-----BEGIN PUBLIC KEY-----\n"
        "MIGfMA0GCSqGSIb3DQEBAQUAA4GNADCBiQKBgQDDvekdPMHN3AYhm/vktJT+YJr7"
        "cI5DcsNKqdsx5DZX0gDuWFuIjzdwButrIYPNmRJ1G8ybDIF7oDW2eEpm5sMbL9zs"
        "9ExXCdvqrn51qELbqj0XxtMTIpaCHFSI50PfPpTFV9Xt/hmyVwokoOXFlAEgCn+Q"
        "CgGs52bFoYMtyi+xEQIDAQAB\n"
        "-----END PUBLIC KEY-----"
    };
    return rsaEncrypt(source.data(), PublicKey);
}

inline auto CreateLoginCaptcha(const std::string_view mobile, const std::string_view aigis = "")
{
    struct
    {
        int retcode{};
        std::string action_type{};
        std::string session_id{};
        int mmt_type{};
        std::string gt{};
        std::string challenge{};
    } GeetestData;
    const std::string RequestBody{ std::format(R"({{"area_code":"{}","mobile":"{}"}})", Encrypt("+86"), Encrypt(mobile)) };
    std::map<std::string, std::string> headers{ GetRequestHeader() };
    headers["DS"] = DataSignAlgorithmVersionGen2(RequestBody, "");
    if (!aigis.empty())
    {
        headers["X-Rpc-Aigis"] = aigis;
    }
    HttpClient h;
    std::string s;
    h.PostRequest(s, mhy_passport_account_verifier, RequestBody, headers, true);
    //std::cout << s << std::endl;
    std::string bodystr{};
    if (size_t startPos = s.find_last_of("\n"); startPos != std::string::npos)
    {
        bodystr = s.substr(startPos + 1, bodystr.size() - startPos);
    }
    json::Json body{};
    body.parse(bodystr);
    GeetestData.retcode = body["retcode"];
    if (GeetestData.retcode == 0)
    {
        GeetestData.retcode = body["retcode"];
        GeetestData.action_type = body["data"]["action_type"];
    }
    else if (GeetestData.retcode == -3006)
    {
        return GeetestData;
    }
    else if (GeetestData.retcode == -3101)
    {
        constexpr std::string_view headerKey{ "X-Rpc-Aigis: " };
        std::string Aigis;
        if (size_t startPos = s.find(headerKey); startPos != std::string::npos)
        {
            startPos += headerKey.length();
            size_t endPos = s.find("\n", startPos);
            Aigis = s.substr(startPos, endPos - startPos);
        }
        json::Json j1{};
        j1.parse(Aigis);
        std::string data{ j1["data"] };
        data = unescapeString(data);
        json::Json j2{};
        j2.parse(data);

        json::Json body{};
        body.parse(bodystr);
        GeetestData.retcode = body["retcode"];
        GeetestData.session_id = j1["session_id"];
        GeetestData.mmt_type = j1["mmt_type"];
        GeetestData.gt = j2["gt"];
        GeetestData.challenge = j2["challenge"];
    }
    return GeetestData;
}

inline auto LoginByMobileCaptcha(const std::string_view actionType, const std::string_view mobile, const std::string_view captcha, const std::string_view aigis = "")
{
    struct
    {
        int retcode{};
        struct
        {
            std::string V2Token{};
            std::string aid{};
            std::string mid{};
        } data;
    } result;
    const std::string RequestBody{ std::format(R"({{"area_code":"{}","action_type":"{}","captcha":"{}","mobile":"{}"}})", Encrypt("+86"), actionType, captcha, Encrypt(mobile)) };
    std::map<std::string, std::string> headers{ GetRequestHeader() };
    headers["DS"] = DataSignAlgorithmVersionGen2(RequestBody, "");
    if (!aigis.empty())
    {
        headers["X-Rpc-Aigis"] = aigis;
    }
    HttpClient h;
    std::string s;
    h.PostRequest(s, URL_LoginByMobileCaptcha, RequestBody, headers);
    //std::cout << s << std::endl;
    json::Json j{};
    j.parse(s);
    result.retcode = j["retcode"];
    if (result.retcode == -3205)
    {
        return result;
    }
    else if (result.retcode == 0)
    {
        result.data.V2Token = j["data"]["token"]["token"];
        result.data.aid = j["data"]["user_info"]["aid"];
        result.data.mid = j["data"]["user_info"]["mid"];
    }
    return result;
}

inline std::string PandaScanQRCode(const std::string_view url, const std::string_view ticket, GameType gameType)
{
    if (url.empty() || ticket.empty())
    {
        return {};
    }

    const std::string body{ std::format(
        R"({{"passport_app_id":"bll8iq97cem8","ticket":"{}","app_id":{},"device":"{}","ts":{}}})",
        ticket,
        static_cast<int>(gameType),
        device_id,
        GetUnixTimeStampSeconds()) };
    std::string response;
    HttpClient client;
    if (!client.PostRequest(response, url.data(), body, GetPassportQRCodeHeader("bll8iq97cem8")))
    {
        return {};
    }

    json::Json j;
    j.parse(response);
    if (static_cast<int>(j["retcode"]) != 0)
    {
        return {};
    }
    std::string passportQrUrl{ static_cast<std::string>(j["data"]["passport_qr_url"]) };
    replace0026WithAmpersand(passportQrUrl);
    return passportQrUrl;
}

inline bool PassportQRCodeLogin(
    const std::string_view qrCode,
    const std::string_view stoken,
    const std::string_view mid,
    const bool confirm)
{
    const std::string ticket{ GetUrlQueryParam(qrCode, "tk") };
    const std::string tokenTypes{ GetUrlQueryParam(qrCode, "token_types") };
    if (ticket.empty() || tokenTypes.empty() || stoken.empty() || mid.empty())
    {
        return false;
    }

    const std::string body{ std::format(
        R"({{"ticket":"{}","token_types":["{}"]}})",
        ticket,
        tokenTypes) };
    auto headers{ GetPassportQRCodeHeader("bll8iq97cem8") };
    headers["Cookie"] = "stoken=" + std::string(stoken) + ";mid=" + std::string(mid);

    std::string response;
    HttpClient client;
    const char* url = confirm ? mhy_passport_confirm_qr_login : mhy_passport_scan_qr_login;
    if (!client.PostRequest(response, url, body, headers))
    {
        return false;
    }
    json::Json j;
    j.parse(response);
    return static_cast<int>(j["retcode"]) == 0;
}

inline bool ScanPassportQRLogin(
    const std::string_view qrCode,
    const std::string_view stoken,
    const std::string_view mid)
{
    return PassportQRCodeLogin(qrCode, stoken, mid, false);
}

inline bool ConfirmPassportQRLogin(
    const std::string_view qrCode,
    const std::string_view stoken,
    const std::string_view mid)
{
    return PassportQRCodeLogin(qrCode, stoken, mid, true);
}

// Kept for source compatibility with integrations that still call the old helper.
inline bool ScanQRLogin(const std::string_view url, const std::string_view ticket, GameType gameType)
{
    return !PandaScanQRCode(url, ticket, gameType).empty();
}

inline bool ConfirmQRLogin(const std::string_view url, const std::string_view uid, const std::string_view gameToken, const std::string_view ticket, GameType gameType)
{
    std::string response;
    json::Json payload;
    payload["proto"] = "Account";
    payload["raw"] = std::format(R"({{\"uid\":\"{}\",\"token\":\"{}\"}})", uid, gameToken);
    json::Json data;
    data["app_id"] = static_cast<int>(gameType);
    data["device"] = device_id;
    data["payload"] = payload;
    data["ticket"] = ticket.data();
    HttpClient client;
    client.PostRequest(response, url.data(), data.str());
    json::Json j;
    j.parse(response);
    return static_cast<int>(j["retcode"]) == 0;
}

