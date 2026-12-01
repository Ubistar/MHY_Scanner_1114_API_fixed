#pragma once

#include <algorithm>
#include <cctype>
#include <format>
#include <map>
#include <optional>
#include <random>
#include <sstream>
#include <string>
#include <string_view>
#include <tuple>
#include <unordered_map>

#include <Json.h>
#include <nlohmann/json.hpp>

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

inline const std::string& get_device_id()
{
    static const std::string device_id{ CreateUUID::CreateUUID4() };
    return device_id;
}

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
        { "x-rpc-device_id", get_device_id() },
        { "x-rpc-device_name", "" },
        { "x-rpc-game_biz", "bbs_cn" },
        { "x-rpc-sdk_version", "2.16.0" }

    };
    return header;
}

inline std::map<std::string, std::string> GetPassportQRCodeHeader(const std::string_view appId)
{
    return {
        { "Content-Type", "application/json" },
        { "x-rpc-app_id", std::string(appId) },
        { "x-rpc-device_id", get_device_id() }
    };
}

inline std::tuple<int, std::string, std::string> GetLoginQrcodeUrl()
{
    HttpClient h;
    std::string res;
    if (!h.PostRequest(res, mhy_passport_create_qr_login, "", GetPassportQRCodeHeader("dw9y09jqjpxc")))
    {
        return { -1, {}, {} };
    }

    const auto j = nlohmann::json::parse(res, nullptr, false);
    if (j.is_discarded() || !j.is_object())
    {
        return { -1, {}, {} };
    }

    const int retcode = j.value("retcode", -1);
    if (retcode != 0 || !j.contains("data") || !j["data"].is_object())
    {
        return { retcode != 0 ? retcode : -1, {}, {} };
    }

    const auto& data = j["data"];
    if (!data.contains("ticket") || !data["ticket"].is_string() ||
        !data.contains("url") || !data["url"].is_string())
    {
        return { -1, {}, {} };
    }

    return { 0, data["ticket"].get<std::string>(), data["url"].get<std::string>() };
}

inline std::tuple<LoginQRCodeState, std::string, std::string, std::string> GetQRCodeState(const std::string_view ticket)
{
    if (ticket.empty())
    {
        return { LoginQRCodeState::Expired, {}, {}, {} };
    }

    HttpClient h;
    std::string res;
    const std::string body{ nlohmann::json{ { "ticket", std::string(ticket) } }.dump() };
    if (!h.PostRequest(res, mhy_passport_query_qr_login_status, body, GetPassportQRCodeHeader("dw9y09jqjpxc")))
    {
        return { LoginQRCodeState::Expired, {}, {}, {} };
    }

    const auto data = nlohmann::json::parse(res, nullptr, false);
    if (data.is_discarded() || !data.is_object() || data.value("retcode", -1) != 0)
    {
        return { LoginQRCodeState::Expired, {}, {}, {} };
    }
    if (!data.contains("data") || !data["data"].is_object())
    {
        return { LoginQRCodeState::Expired, {}, {}, {} };
    }

    static const std::unordered_map<std::string, LoginQRCodeState> stateMap{
        { "Created", LoginQRCodeState::Created },
        { "Init", LoginQRCodeState::Created },
        { "Scanned", LoginQRCodeState::Scanned },
        { "Confirmed", LoginQRCodeState::Confirmed },
    };

    const auto& d = data["data"];
    if (!d.contains("status") || !d["status"].is_string())
    {
        return { LoginQRCodeState::Expired, {}, {}, {} };
    }

    const auto it = stateMap.find(d["status"].get<std::string>());
    if (it == stateMap.end())
    {
        return { LoginQRCodeState::Expired, {}, {}, {} };
    }

    if (it->second == LoginQRCodeState::Confirmed)
    {
        if (!d.contains("tokens") || !d["tokens"].is_array() || d["tokens"].empty() ||
            !d["tokens"][0].is_object() || !d["tokens"][0].contains("token") || !d["tokens"][0]["token"].is_string() ||
            !d.contains("user_info") || !d["user_info"].is_object() ||
            !d["user_info"].contains("aid") || !d["user_info"]["aid"].is_string() ||
            !d["user_info"].contains("mid") || !d["user_info"]["mid"].is_string())
        {
            return { LoginQRCodeState::Expired, {}, {}, {} };
        }
        const auto stoken = d["tokens"][0]["token"].get<std::string>();
        const auto uid = d["user_info"]["aid"].get<std::string>();
        const auto mid = d["user_info"]["mid"].get<std::string>();
        return { LoginQRCodeState::Confirmed, uid, mid, stoken };
    }

    return { it->second, {}, {}, {} };
}

inline std::string getMysUserName(const std::string_view uid)
{
    std::string re;
    HttpClient h;
    const std::string url{ std::format("{}?uid={}", mhy_mys_uesrinfo, uid) };
    if (!h.GetRequest(re, url.c_str()))
    {
        return {};
    }
    const auto j = nlohmann::json::parse(re, nullptr, false);
    if (j.is_discarded() || !j.is_object() ||
        !j.contains("data") || !j["data"].is_object() ||
        !j["data"].contains("user_info") || !j["data"]["user_info"].is_object() ||
        !j["data"]["user_info"].contains("nickname") || !j["data"]["user_info"]["nickname"].is_string())
    {
        return {};
    }
    return j["data"]["user_info"]["nickname"].get<std::string>();
}

inline auto getStokenByGameToken(const std::string_view uid, const std::string_view game_token)
    -> std::optional<std::tuple<std::string, std::string>>
{
    static const std::map<std::string, std::string> headers = {
        { "x-rpc-app_id", "bll8iq97cem8" },
        { "Referer", "https://app.mihoyo.com" },
        { "User-Agent", "Mozilla/5.0 (Linux; Android 12; LIO-AN00 Build/TKQ1.220829.002; wv) AppleWebKit/537.36 (KHTML, like Gecko) "
                        "Version/4.0 Chrome/103.0.5060.129 Mobile Safari/537.36 miHoYoBBS/2.67.1" }
    };
    std::string re;
    HttpClient h;
    if (!h.PostRequest(re, mhy_takumi_game_token_stoken,
                       std::format("{{\"account_id\":{},\"game_token\":\"{}\"}}", uid, game_token),
                       headers))
    {
        return std::nullopt;
    }
    const auto j = nlohmann::json::parse(re, nullptr, false);
    if (!j.is_discarded() && j.is_object() && j.value("retcode", -1) == 0 &&
        j.contains("data") && j["data"].is_object() &&
        j["data"].contains("user_info") && j["data"]["user_info"].is_object() &&
        j["data"]["user_info"].contains("mid") && j["data"]["user_info"]["mid"].is_string() &&
        j["data"].contains("token") && j["data"]["token"].is_object() &&
        j["data"]["token"].contains("token") && j["data"]["token"]["token"].is_string())
    {
        return std::make_optional(std::make_tuple(
            j["data"]["user_info"]["mid"].get<std::string>(),
            j["data"]["token"]["token"].get<std::string>()));
    }
    return std::nullopt;
}

inline auto GetGameTokenByStoken(const std::string_view stoken, const std::string_view mid)
    -> std::optional<std::string>
{
    auto parseGameToken = [](const std::string& response) -> std::optional<std::string> {
        const auto j = nlohmann::json::parse(response, nullptr, false);
        if (!j.is_discarded() && j.is_object() && j.value("retcode", -1) == 0 &&
            j.contains("data") && j["data"].is_object() &&
            j["data"].contains("game_token") && j["data"]["game_token"].is_string())
        {
            return j["data"]["game_token"].get<std::string>();
        }
        return std::nullopt;
    };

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
        return parseGameToken(response);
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
        { "stoken", std::string(stoken) },
        { "mid", std::string(mid) },
    };
    std::string response;
    const std::string url{ std::format("{}?{}", mhy_takumi_game_token, HttpClient::MapToQueryString(params)) };
    if (!client.GetRequest(response, url.c_str()))
    {
        return std::nullopt;
    }
    return parseGameToken(response);
}

inline bool CheckStokenValid(const std::string_view stoken, const std::string_view mid, const std::string_view uid)
{
    if (stoken.empty() || mid.empty() || uid.empty())
    {
        return false;
    }

    HttpClient client;
    std::string response;
    const std::map<std::string, std::string> headers{
        { "Cookie", "stuid=" + std::string(uid) + ";stoken=" + std::string(stoken) + ";mid=" + std::string(mid) }
    };
    const std::string url{ std::format("{}?action_type=game_role", mhy_takumi_action_ticket_stoken) };
    if (!client.GetRequest(response, url.c_str(), headers))
    {
        return false;
    }

    const auto j = nlohmann::json::parse(response, nullptr, false);
    if (j.is_discarded() || !j.is_object())
    {
        return false;
    }
    return j.value("retcode", -1) == 0;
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
    const std::string sourceStr{ source };
    return rsaEncrypt(sourceStr.c_str(), PublicKey);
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
    const std::string RequestBody{ nlohmann::json{
        { "area_code", Encrypt("+86") },
        { "mobile", Encrypt(mobile) } }
                                       .dump() };
    std::map<std::string, std::string> headers{ GetRequestHeader() };
    headers["DS"] = DataSignAlgorithmVersionGen2(RequestBody, "");
    if (!aigis.empty())
    {
        headers["X-Rpc-Aigis"] = std::string(aigis);
    }
    HttpClient h;
    std::string s;
    if (!h.PostRequest(s, mhy_passport_account_verifier, RequestBody, headers, true))
    {
        GeetestData.retcode = -1;
        return GeetestData;
    }

    std::string headerPart{};
    std::string bodystr{ s };
    if (const size_t pos = s.rfind("\r\n\r\n"); pos != std::string::npos)
    {
        headerPart = s.substr(0, pos);
        bodystr = s.substr(pos + 4);
    }
    else if (const size_t pos2 = s.rfind("\n\n"); pos2 != std::string::npos)
    {
        headerPart = s.substr(0, pos2);
        bodystr = s.substr(pos2 + 2);
    }
    else if (const size_t pos3 = s.find_last_of('\n'); pos3 != std::string::npos)
    {
        headerPart = s.substr(0, pos3);
        bodystr = s.substr(pos3 + 1);
    }

    const auto body = nlohmann::json::parse(bodystr, nullptr, false);
    if (body.is_discarded() || !body.is_object())
    {
        GeetestData.retcode = -1;
        return GeetestData;
    }
    GeetestData.retcode = body.value("retcode", -1);
    if (GeetestData.retcode == 0)
    {
        if (body.contains("data") && body["data"].is_object() &&
            body["data"].contains("action_type") && body["data"]["action_type"].is_string())
        {
            GeetestData.action_type = body["data"]["action_type"].get<std::string>();
        }
    }
    else if (GeetestData.retcode == -3006)
    {
        return GeetestData;
    }
    else if (GeetestData.retcode == -3101)
    {
        std::string lowerHeaders{ headerPart };
        std::transform(lowerHeaders.begin(), lowerHeaders.end(), lowerHeaders.begin(),
                       [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
        constexpr std::string_view headerKey{ "x-rpc-aigis:" };
        if (size_t startPos = lowerHeaders.find(headerKey); startPos != std::string::npos)
        {
            startPos += headerKey.length();
            while (startPos < headerPart.size() && (headerPart[startPos] == ' ' || headerPart[startPos] == '\t'))
            {
                ++startPos;
            }
            size_t endPos = headerPart.find('\n', startPos);
            if (endPos == std::string::npos)
            {
                endPos = headerPart.size();
            }
            if (endPos > startPos && headerPart[endPos - 1] == '\r')
            {
                --endPos;
            }
            const std::string aigisHeader = headerPart.substr(startPos, endPos - startPos);
            const auto j1 = nlohmann::json::parse(aigisHeader, nullptr, false);
            if (!j1.is_discarded() && j1.is_object() && j1.contains("data") && j1["data"].is_string())
            {
                const auto j2 = nlohmann::json::parse(j1["data"].get<std::string>(), nullptr, false);
                if (!j2.is_discarded() && j2.is_object())
                {
                    GeetestData.session_id = j1.value("session_id", std::string{});
                    GeetestData.mmt_type = j1.value("mmt_type", 0);
                    GeetestData.gt = j2.value("gt", std::string{});
                    GeetestData.challenge = j2.value("challenge", std::string{});
                }
            }
        }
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
    const std::string RequestBody{ nlohmann::json{
        { "area_code", Encrypt("+86") },
        { "action_type", std::string(actionType) },
        { "captcha", std::string(captcha) },
        { "mobile", Encrypt(mobile) } }
                                       .dump() };
    std::map<std::string, std::string> headers{ GetRequestHeader() };
    headers["DS"] = DataSignAlgorithmVersionGen2(RequestBody, "");
    if (!aigis.empty())
    {
        headers["X-Rpc-Aigis"] = std::string(aigis);
    }
    HttpClient h;
    std::string s;
    if (!h.PostRequest(s, URL_LoginByMobileCaptcha, RequestBody, headers))
    {
        result.retcode = -1;
        return result;
    }
    const auto j = nlohmann::json::parse(s, nullptr, false);
    if (j.is_discarded() || !j.is_object())
    {
        result.retcode = -1;
        return result;
    }
    result.retcode = j.value("retcode", -1);
    if (result.retcode == -3205)
    {
        return result;
    }
    else if (result.retcode == 0 && j.contains("data") && j["data"].is_object())
    {
        const auto& d = j["data"];
        if (d.contains("token") && d["token"].is_object() && d["token"].contains("token") && d["token"]["token"].is_string())
        {
            result.data.V2Token = d["token"]["token"].get<std::string>();
        }
        if (d.contains("user_info") && d["user_info"].is_object())
        {
            result.data.aid = d["user_info"].value("aid", std::string{});
            result.data.mid = d["user_info"].value("mid", std::string{});
        }
    }
    return result;
}

inline std::string PandaScanQRCode(const std::string_view url, const std::string_view ticket, GameType gameType)
{
    if (url.empty() || ticket.empty())
    {
        return {};
    }

    const std::string body{ nlohmann::json{
        { "passport_app_id", "bll8iq97cem8" },
        { "ticket", std::string(ticket) },
        { "app_id", static_cast<int>(gameType) },
        { "device", get_device_id() },
        { "ts", GetUnixTimeStampSeconds() } }
                                .dump() };
    std::string response;
    HttpClient client;
    const std::string urlStr{ url };
    if (!client.PostRequest(response, urlStr.c_str(), body, GetPassportQRCodeHeader("bll8iq97cem8")))
    {
        return {};
    }

    const auto j = nlohmann::json::parse(response, nullptr, false);
    if (j.is_discarded() || !j.is_object() || j.value("retcode", -1) != 0)
    {
        return {};
    }
    if (!j.contains("data") || !j["data"].is_object())
    {
        return {};
    }
    const auto& d = j["data"];
    if (d.contains("passport_qr_url") && d["passport_qr_url"].is_string())
    {
        return d["passport_qr_url"].get<std::string>();
    }
    return {};
}

enum class QRLoginAction
{
    Scan,
    Confirm
};

template<QRLoginAction Action>
inline bool QRCodeLogin(const std::string_view stoken,
                        const std::string_view mid,
                        const std::string_view passportUrl)
{
    const std::string tk{ ExtractRawUrlParam(passportUrl, "tk") };
    const std::string tokenTypes{ ExtractRawUrlParam(passportUrl, "token_types") };
    if (tk.empty() || tokenTypes.empty() || stoken.empty() || mid.empty())
    {
        return false;
    }

    const std::string body{
        nlohmann::json{
            { "ticket", tk },
            { "token_types", nlohmann::json::array({ tokenTypes }) } }
            .dump()
    };

    auto headers{ GetPassportQRCodeHeader("bll8iq97cem8") };
    headers["Cookie"] = "stoken=" + std::string(stoken) + ";mid=" + std::string(mid);

    constexpr const char* url =
        []() constexpr {
            if constexpr (Action == QRLoginAction::Scan)
            {
                return mhy_passport_scan_qr_login;
            }
            else
            {
                return mhy_passport_confirm_qr_login;
            }
        }();

    std::string response;
    HttpClient client;
    if (!client.PostRequest(response, url, body, headers))
    {
        return false;
    }

    const auto j = nlohmann::json::parse(response, nullptr, false);
    if (j.is_discarded() || !j.is_object())
    {
        return false;
    }
    return j.value("retcode", -1) == 0;
}

inline bool ScanPassportQRLogin(
    const std::string_view qrCode,
    const std::string_view stoken,
    const std::string_view mid)
{
    return QRCodeLogin<QRLoginAction::Scan>(stoken, mid, qrCode);
}

inline bool ConfirmPassportQRLogin(
    const std::string_view qrCode,
    const std::string_view stoken,
    const std::string_view mid)
{
    return QRCodeLogin<QRLoginAction::Confirm>(stoken, mid, qrCode);
}

// Kept for source compatibility with integrations that still call the old helper.
inline bool ScanQRLogin(const std::string_view url, const std::string_view ticket, GameType gameType)
{
    return !PandaScanQRCode(url, ticket, gameType).empty();
}

inline bool ConfirmQRLogin(const std::string_view url, const std::string_view uid, const std::string_view gameToken, const std::string_view ticket, GameType gameType)
{
    std::string response;
    const nlohmann::json payload{
        { "proto", "Account" },
        { "raw", nlohmann::json{ { "uid", std::string(uid) }, { "token", std::string(gameToken) } }.dump() }
    };
    const nlohmann::json data{
        { "app_id", static_cast<int>(gameType) },
        { "device", get_device_id() },
        { "payload", payload },
        { "ticket", std::string(ticket) }
    };
    HttpClient client;
    const std::string urlStr{ url };
    if (!client.PostRequest(response, urlStr.c_str(), data.dump()))
    {
        return false;
    }
    const auto j = nlohmann::json::parse(response, nullptr, false);
    if (j.is_discarded() || !j.is_object())
    {
        return false;
    }
    return j.value("retcode", -1) == 0;
}

