#include "donya/bridge/protocol.h"
#include "donya/services/system_service.h"

#include <catch2/catch_test_macros.hpp>

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

using donya::bridge::parseRequest;
using donya::bridge::protocolVersion;

TEST_CASE("bridge protocol parses a versioned request")
{
    const auto parsed = parseRequest(QStringLiteral(
        R"({"protocolVersion":1,"type":"request","requestId":"req-7","method":"system.ping","payload":{}})"));

    REQUIRE(parsed.request.has_value());
    CHECK(parsed.request->requestId == QStringLiteral("req-7"));
    CHECK(parsed.request->method == QStringLiteral("system.ping"));
    CHECK(parsed.request->payload.isEmpty());
    CHECK_FALSE(parsed.error.has_value());
}

TEST_CASE("bridge protocol rejects malformed JSON and invalid request fields")
{
    SECTION("malformed JSON")
    {
        const auto parsed = parseRequest(QStringLiteral("{not-json"));
        REQUIRE(parsed.error.has_value());
        CHECK(parsed.error->code == QStringLiteral("INVALID_JSON"));
    }

    SECTION("missing request id")
    {
        const auto parsed = parseRequest(QStringLiteral(
            R"({"protocolVersion":1,"type":"request","method":"system.ping","payload":{}})"));
        REQUIRE(parsed.error.has_value());
        CHECK(parsed.error->code == QStringLiteral("INVALID_REQUEST"));
    }

    SECTION("payload must be an object")
    {
        const auto parsed = parseRequest(QStringLiteral(
            R"({"protocolVersion":1,"type":"request","requestId":"req-8","method":"system.ping","payload":[]})"));
        REQUIRE(parsed.error.has_value());
        CHECK(parsed.error->code == QStringLiteral("INVALID_ARGUMENT"));
        CHECK(parsed.requestId == QStringLiteral("req-8"));
    }
}

TEST_CASE("bridge protocol reports unsupported versions with the request id")
{
    const auto parsed = parseRequest(QStringLiteral(
        R"({"protocolVersion":2,"type":"request","requestId":"req-9","method":"system.ping","payload":{}})"));

    REQUIRE(parsed.error.has_value());
    CHECK(parsed.error->code == QStringLiteral("UNSUPPORTED_PROTOCOL_VERSION"));
    CHECK(parsed.requestId == QStringLiteral("req-9"));
}

TEST_CASE("bridge protocol serializers preserve correlation and event envelopes")
{
    const QJsonObject success = QJsonDocument::fromJson(
        donya::bridge::successResponse(QStringLiteral("req-10"), {
            {QStringLiteral("pong"), true}
        }).toUtf8()).object();
    CHECK(success.value(QStringLiteral("requestId")).toString() == QStringLiteral("req-10"));
    CHECK(success.value(QStringLiteral("protocolVersion")).toInt() == protocolVersion);
    CHECK(success.value(QStringLiteral("success")).toBool());

    const QJsonObject failure = QJsonDocument::fromJson(
        donya::bridge::errorResponse(QStringLiteral("req-11"), {
            QStringLiteral("UNSUPPORTED_METHOD"),
            QStringLiteral("Not supported.")
        }).toUtf8()).object();
    CHECK(failure.value(QStringLiteral("requestId")).toString() == QStringLiteral("req-11"));
    CHECK(failure.value(QStringLiteral("error")).toObject()
        .value(QStringLiteral("code")).toString() == QStringLiteral("UNSUPPORTED_METHOD"));

    const QJsonObject event = QJsonDocument::fromJson(
        donya::bridge::eventMessage(QStringLiteral("system.statusChanged"), {
            {QStringLiteral("status"), QStringLiteral("ready")}
        }).toUtf8()).object();
    CHECK(event.value(QStringLiteral("type")).toString() == QStringLiteral("event"));
    CHECK(event.value(QStringLiteral("event")).toString() == QStringLiteral("system.statusChanged"));
}

TEST_CASE("system service exposes only implemented capabilities")
{
    const donya::services::SystemService service(false);

    const auto ping = service.handle({
        QStringLiteral("ping-1"), QStringLiteral("system.ping"), {}
    });
    CHECK_FALSE(ping.error.has_value());
    CHECK(ping.payload.value(QStringLiteral("pong")).toBool());
    CHECK(ping.payload.value(QStringLiteral("timestamp")).isString());

    const auto info = service.handle({
        QStringLiteral("info-1"), QStringLiteral("system.getInfo"), {}
    });
    CHECK(info.payload.value(QStringLiteral("applicationName")).toString() == QStringLiteral("Donya"));
    CHECK(info.payload.value(QStringLiteral("protocolVersion")).toInt() == protocolVersion);
    CHECK_FALSE(info.payload.value(QStringLiteral("developmentMode")).toBool());

    const auto capabilities = service.handle({
        QStringLiteral("caps-1"), QStringLiteral("system.getCapabilities"), {}
    });
    const QJsonArray methods = capabilities.payload.value(QStringLiteral("methods")).toArray();
    CHECK(methods.contains(QStringLiteral("system.ping")));
    CHECK(methods.contains(QStringLiteral("audio.play")));
    CHECK(methods.contains(QStringLiteral("audio.getState")));
    CHECK(methods.contains(QStringLiteral("metadata.extract")));
    const QJsonArray events = capabilities.payload.value(QStringLiteral("events")).toArray();
    CHECK(events.contains(QStringLiteral("audio.stateChanged")));
    CHECK(events.contains(QStringLiteral("metadata.completed")));

    const auto unsupported = service.handle({
        QStringLiteral("unknown-1"), QStringLiteral("system.unknown"), {}
    });
    REQUIRE(unsupported.error.has_value());
    CHECK(unsupported.error->code == QStringLiteral("UNSUPPORTED_METHOD"));
}
