#pragma once

/// @file sdp_parser.hpp
/// @brief SDP text parser — converts raw SDP into a SessionDescription data model.

#include <array>
#include <charconv>
#include <cstddef>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

#include "iora/sdp/session_description.hpp"

namespace iora {
namespace sdp {

/// Describes a fatal parse error.
struct ParseError
{
  std::size_t line = 0;            ///< Line number (1-based)
  std::string message;             ///< Human-readable description

  bool operator==(const ParseError& other) const noexcept
  {
    return line == other.line && message == other.message;
  }

  bool operator!=(const ParseError& other) const noexcept
  {
    return !(*this == other);
  }
};

/// Describes a non-fatal parse warning.
struct ParseWarning
{
  std::size_t line = 0;            ///< Line number (1-based)
  std::string message;             ///< Human-readable description

  bool operator==(const ParseWarning& other) const noexcept
  {
    return line == other.line && message == other.message;
  }

  bool operator!=(const ParseWarning& other) const noexcept
  {
    return !(*this == other);
  }
};

/// Result type returned by parse operations.
template<typename T>
struct ParseResult
{
  std::optional<T> value;                  ///< Parsed result (present on success)
  std::optional<ParseError> error;         ///< Fatal error (present on failure)
  std::vector<ParseWarning> warnings;      ///< Non-fatal issues

  bool hasValue() const noexcept { return value.has_value(); }
  bool hasError() const noexcept { return error.has_value(); }
};

/// Controls parser behavior.
struct SdpParserOptions
{
  bool strict = false;                     ///< Reject on any malformed line
  bool requireVersion = true;              ///< Require v=0 as first line
  bool requireOrigin = true;               ///< Require o= line
  bool requireSessionName = true;          ///< Require s= line
  bool requireTiming = false;              ///< Require at least one t= line
  std::size_t maxLineLength = 4096;        ///< Max line length (DoS prevention)
  std::size_t maxMediaSections = 64;       ///< Max m= sections (resource exhaustion prevention)

  bool operator==(const SdpParserOptions& other) const noexcept
  {
    return strict == other.strict
        && requireVersion == other.requireVersion
        && requireOrigin == other.requireOrigin
        && requireSessionName == other.requireSessionName
        && requireTiming == other.requireTiming
        && maxLineLength == other.maxLineLength
        && maxMediaSections == other.maxMediaSections;
  }

  bool operator!=(const SdpParserOptions& other) const noexcept
  {
    return !(*this == other);
  }
};

namespace detail {

inline std::string_view trimView(std::string_view s)
{
  while (!s.empty() && (s.front() == ' ' || s.front() == '\t'))
  {
    s.remove_prefix(1);
  }
  while (!s.empty() && (s.back() == ' ' || s.back() == '\t'))
  {
    s.remove_suffix(1);
  }
  return s;
}

inline std::vector<std::string_view> splitLines(std::string_view text)
{
  std::vector<std::string_view> lines;
  std::size_t pos = 0;
  while (pos < text.size())
  {
    auto cr = text.find('\r', pos);
    auto lf = text.find('\n', pos);

    std::size_t eol;
    std::size_t next;
    if (cr != std::string_view::npos && lf == cr + 1)
    {
      eol = cr;
      next = lf + 1;
    }
    else if (lf != std::string_view::npos)
    {
      eol = lf;
      next = lf + 1;
    }
    else if (cr != std::string_view::npos)
    {
      eol = cr;
      next = cr + 1;
    }
    else
    {
      lines.push_back(text.substr(pos));
      break;
    }
    lines.push_back(text.substr(pos, eol - pos));
    pos = next;
  }
  return lines;
}

inline bool parseLineTypeValue(std::string_view line, char& type, std::string_view& value)
{
  if (line.size() < 2 || line[1] != '=')
  {
    return false;
  }
  type = line[0];
  value = line.substr(2);
  return true;
}

inline std::string_view firstToken(std::string_view s)
{
  auto sp = s.find(' ');
  return sp != std::string_view::npos ? s.substr(0, sp) : s;
}

inline std::string_view restAfterSpace(std::string_view s)
{
  auto sp = s.find(' ');
  return sp != std::string_view::npos ? s.substr(sp + 1) : std::string_view{};
}

inline std::optional<std::uint32_t> parseUint32(std::string_view s)
{
  std::uint32_t val = 0;
  auto [ptr, ec] = std::from_chars(s.data(), s.data() + s.size(), val);
  if (ec != std::errc{} || ptr != s.data() + s.size())
  {
    return std::nullopt;
  }
  return val;
}

inline std::optional<std::uint16_t> parseUint16(std::string_view s)
{
  std::uint16_t val = 0;
  auto [ptr, ec] = std::from_chars(s.data(), s.data() + s.size(), val);
  if (ec != std::errc{} || ptr != s.data() + s.size())
  {
    return std::nullopt;
  }
  return val;
}

inline std::optional<std::uint8_t> parseUint8(std::string_view s)
{
  std::uint8_t val = 0;
  auto [ptr, ec] = std::from_chars(s.data(), s.data() + s.size(), val);
  if (ec != std::errc{} || ptr != s.data() + s.size())
  {
    return std::nullopt;
  }
  return val;
}

inline std::optional<std::uint64_t> parseUint64(std::string_view s)
{
  std::uint64_t val = 0;
  auto [ptr, ec] = std::from_chars(s.data(), s.data() + s.size(), val);
  if (ec != std::errc{} || ptr != s.data() + s.size())
  {
    return std::nullopt;
  }
  return val;
}

inline std::optional<double> parseDouble(std::string_view s)
{
  if (s.empty())
  {
    return std::nullopt;
  }
  double val = 0.0;
  double frac = 0.0;
  double divisor = 1.0;
  bool hasDot = false;
  bool negative = false;
  std::size_t i = 0;
  if (s[0] == '-')
  {
    negative = true;
    ++i;
  }
  else if (s[0] == '+')
  {
    ++i;
  }
  if (i >= s.size())
  {
    return std::nullopt;
  }
  bool hasDigit = false;
  for (; i < s.size(); ++i)
  {
    if (s[i] == '.')
    {
      if (hasDot) return std::nullopt;
      hasDot = true;
    }
    else if (s[i] >= '0' && s[i] <= '9')
    {
      hasDigit = true;
      if (hasDot)
      {
        divisor *= 10.0;
        frac += static_cast<double>(s[i] - '0') / divisor;
      }
      else
      {
        val = val * 10.0 + static_cast<double>(s[i] - '0');
      }
    }
    else
    {
      return std::nullopt;
    }
  }
  if (!hasDigit)
  {
    return std::nullopt;
  }
  val += frac;
  return negative ? -val : val;
}

inline std::pair<std::string_view, std::string_view> splitAttrNameValue(std::string_view attrLine)
{
  auto colon = attrLine.find(':');
  if (colon == std::string_view::npos)
  {
    return {attrLine, {}};
  }
  return {attrLine.substr(0, colon), attrLine.substr(colon + 1)};
}

/// Discriminated result of parsing an o= value (RFC 4566 §5.2).
///
/// parseOrigin does NOT fabricate on failure. NetworkType/AddressType have
/// value-defaults (IN/IP4), so the older `if (auto x = fromString(s)) field=*x;`
/// idiom silently coerced an unrecognised token to that default — a value the
/// no-fabrication contract forbids. Instead every failure class returns an
/// engaged `error` (and no `value`), letting the o= dispatch reject a
/// present-but-malformed MANDATORY line at the line where it occurs.
///
/// Failure classes (RFC 4566 §5.2 = exactly six fields
/// `username sess-id sess-version nettype addrtype unicast-address`; the
/// unicast-address is a single opaque token — FQDN legal, no family sub-grammar,
/// so it is NOT validated against the addrtype):
///   MalformedFields    — too few fields, a surplus 7th token, or a non-numeric
///                        sess-id / sess-version (RFC 4566 §9: both are 1*DIGIT).
///   UnsupportedNetType — a well-formed but unmodeled nettype (only IN modeled;
///                        e.g. RFC 2848 PINT `TN`, RFC 3108 `ATM`). Rejected
///                        wholesale rather than coerced — offendingToken carries
///                        the raw token for the diagnostic.
///   UnsupportedAddrType— a well-formed but unmodeled addrtype (only IP4/IP6).
/// nettype is checked before addrtype, so a doubly-unmodeled `TN RFC2543`
/// reports the first offending token `TN`.
struct OriginParse
{
  enum class Error
  {
    None,
    MalformedFields,
    UnsupportedNetType,
    UnsupportedAddrType
  };
  std::optional<Origin> value;      ///< Engaged on success only.
  Error error = Error::None;        ///< Failure class (None on success).
  std::string offendingToken;       ///< Raw unmodeled token, for the diagnostic.
};

/// True iff `s` is a non-empty run of ASCII digits (RFC 4566 §9 `1*DIGIT`).
inline bool isAllDigits(const std::string& s)
{
  if (s.empty())
  {
    return false;
  }
  for (char c : s)
  {
    if (c < '0' || c > '9')
    {
      return false;
    }
  }
  return true;
}

/// Reads an o= value (the bytes after "o=") as whitespace-separated tokens.
/// Returns the six tokens when there are exactly six (RFC 8866 §5.2), else
/// std::nullopt. parseOrigin and OfferAnswer::continueOrigin both count o=
/// fields with this reader.
inline std::optional<std::array<std::string, 6>> originFields(std::string_view value)
{
  std::istringstream iss{std::string(value)};
  std::array<std::string, 6> fields;
  for (auto& field : fields)
  {
    if (!(iss >> field))
    {
      return std::nullopt;
    }
  }

  // §5.2 defines exactly six subfields; a surplus token is malformed.
  std::string surplus;
  if (iss >> surplus)
  {
    return std::nullopt;
  }
  return fields;
}

inline OriginParse parseOrigin(std::string_view value)
{
  auto fields = originFields(value);
  if (!fields)
  {
    return {std::nullopt, OriginParse::Error::MalformedFields, {}};
  }
  const std::string& username = (*fields)[0];
  const std::string& sessId = (*fields)[1];
  const std::string& sessVersion = (*fields)[2];
  const std::string& netTypeStr = (*fields)[3];
  const std::string& addrTypeStr = (*fields)[4];
  const std::string& address = (*fields)[5];

  // §9 ABNF: sess-id and sess-version are 1*DIGIT. Reject a non-numeric value
  // rather than preserve it — §5.2 field 2/3, checked before the type tokens so
  // the earliest malformed field is reported.
  if (!isAllDigits(sessId) || !isAllDigits(sessVersion))
  {
    return {std::nullopt, OriginParse::Error::MalformedFields, {}};
  }

  auto nt = networkTypeFromString(netTypeStr);
  if (!nt)
  {
    return {std::nullopt, OriginParse::Error::UnsupportedNetType, netTypeStr};
  }
  auto at = addressTypeFromString(addrTypeStr);
  if (!at)
  {
    return {std::nullopt, OriginParse::Error::UnsupportedAddrType, addrTypeStr};
  }

  Origin o;
  o.username = username;
  o.sessId = sessId;
  o.sessVersion = sessVersion;
  o.netType = *nt;
  o.addrType = *at;
  o.address = address;
  return {std::move(o), OriginParse::Error::None, {}};
}

/// Parses a c= value (RFC 4566 §5.7) into ConnectionData.
///
/// Returns std::nullopt when the line is unusable. A malformed c= MUST NOT
/// yield a default-constructed ConnectionData: at a media section that value
/// would be an engaged-but-empty override that hides an otherwise valid
/// session-level c= from SessionDescription::effectiveConnection.
///
/// The multicast slash notation is address-type dependent. IPv4 is
/// `<base>/<ttl>[/<count>]`; IPv6 is `<base>[/<count>]`, because §5.7 states
/// the TTL "MUST NOT be present for IPv6 multicast". Since the grammar is
/// selected by the address type, an unrecognised nettype or addrtype is a
/// failure rather than a silent fallback to IN/IP4 — coercing it would both
/// mislabel the address family and pick the wrong slash grammar.
///
/// The slash groups are decoded structurally: the address is treated as an
/// opaque string (FQDNs are legal here), so they are NOT validated against the
/// address actually being multicast, and `ttl` / `numberOfAddresses` are not on
/// their own a multicast discriminator. For the same reason §5.7's "IPv4
/// multicast MUST have a TTL" rule is not enforced. Numeric leniency is
/// deliberate: `parseUint8` / `parseUint16` accept leading zeros, which the
/// §5.7 ABNF `integer = POS-DIGIT *DIGIT` forbids. Conversely the ABNF admits
/// a ten-digit address count where the model carries a `std::uint16_t`, so a
/// count above 65535 fails the whole line — an accepted model limitation.
inline std::optional<ConnectionData> parseConnection(std::string_view value)
{
  ConnectionData c;
  std::istringstream iss{std::string(value)};
  std::string netTypeStr, addrTypeStr, address;
  if (!(iss >> netTypeStr >> addrTypeStr >> address))
  {
    return std::nullopt;
  }

  // §5.7 defines exactly three subfields; a surplus token is malformed.
  std::string surplus;
  if (iss >> surplus)
  {
    return std::nullopt;
  }

  auto nt = networkTypeFromString(netTypeStr);
  auto at = addressTypeFromString(addrTypeStr);
  if (!nt || !at)
  {
    return std::nullopt;
  }
  c.netType = *nt;
  c.addrType = *at;

  auto slash = address.find('/');
  if (slash != std::string::npos)
  {
    auto rest = address.substr(slash + 1);
    address = address.substr(0, slash);
    auto slash2 = rest.find('/');
    if (slash2 != std::string::npos)
    {
      if (c.addrType == AddressType::IP6)
      {
        return std::nullopt;
      }
      auto ttl = parseUint8(std::string_view(rest).substr(0, slash2));
      auto num = parseUint16(std::string_view(rest).substr(slash2 + 1));
      if (!ttl || !num)
      {
        return std::nullopt;
      }
      c.ttl = *ttl;
      c.numberOfAddresses = *num;
    }
    else if (c.addrType == AddressType::IP6)
    {
      auto num = parseUint16(rest);
      if (!num)
      {
        return std::nullopt;
      }
      c.numberOfAddresses = *num;
    }
    else
    {
      auto ttl = parseUint8(rest);
      if (!ttl)
      {
        return std::nullopt;
      }
      c.ttl = *ttl;
    }
  }

  if (address.empty())
  {
    return std::nullopt;
  }

  c.address = address;
  return c;
}

inline std::optional<BandwidthInfo> parseBandwidth(std::string_view value)
{
  auto colon = value.find(':');
  if (colon == std::string_view::npos)
  {
    return std::nullopt;
  }
  auto typeStr = value.substr(0, colon);
  auto bwStr = value.substr(colon + 1);
  auto bt = bandwidthTypeFromString(typeStr);
  auto bw = parseUint32(bwStr);
  if (!bt || !bw)
  {
    return std::nullopt;
  }
  return BandwidthInfo{*bt, *bw};
}

inline RtpMapAttribute parseRtpMap(std::string_view value)
{
  RtpMapAttribute attr;
  auto sp = value.find(' ');
  if (sp == std::string_view::npos)
  {
    return attr;
  }
  if (auto pt = parseUint8(value.substr(0, sp)))
  {
    attr.payloadType = *pt;
  }
  auto rest = value.substr(sp + 1);
  auto slash1 = rest.find('/');
  if (slash1 == std::string_view::npos)
  {
    attr.encodingName = std::string(rest);
    return attr;
  }
  attr.encodingName = std::string(rest.substr(0, slash1));
  auto afterName = rest.substr(slash1 + 1);
  auto slash2 = afterName.find('/');
  if (slash2 == std::string_view::npos)
  {
    if (auto cr = parseUint32(afterName))
    {
      attr.clockRate = *cr;
    }
  }
  else
  {
    if (auto cr = parseUint32(afterName.substr(0, slash2)))
    {
      attr.clockRate = *cr;
    }
    if (auto ch = parseUint8(afterName.substr(slash2 + 1)))
    {
      attr.channels = *ch;
    }
  }
  return attr;
}

inline FmtpAttribute parseFmtp(std::string_view value)
{
  FmtpAttribute attr;
  auto sp = value.find(' ');
  if (sp == std::string_view::npos)
  {
    return attr;
  }
  if (auto pt = parseUint8(value.substr(0, sp)))
  {
    attr.payloadType = *pt;
  }
  attr.parameters = std::string(value.substr(sp + 1));

  auto params = std::string_view(attr.parameters);
  while (!params.empty())
  {
    auto semi = params.find(';');
    auto token = semi != std::string_view::npos ? params.substr(0, semi) : params;
    token = trimView(token);
    if (!token.empty())
    {
      auto eq = token.find('=');
      if (eq != std::string_view::npos)
      {
        auto key = std::string(trimView(token.substr(0, eq)));
        auto val = std::string(trimView(token.substr(eq + 1)));
        if (!key.empty())
        {
          attr.parameterMap[key] = val;
        }
      }
    }
    if (semi == std::string_view::npos)
    {
      break;
    }
    params = params.substr(semi + 1);
  }
  return attr;
}

inline RtcpFbAttribute parseRtcpFb(std::string_view value)
{
  RtcpFbAttribute attr;
  auto sp = value.find(' ');
  if (sp == std::string_view::npos)
  {
    return attr;
  }
  attr.payloadType = std::string(value.substr(0, sp));
  auto rest = value.substr(sp + 1);
  auto sp2 = rest.find(' ');
  if (sp2 == std::string_view::npos)
  {
    attr.type = std::string(rest);
  }
  else
  {
    attr.type = std::string(rest.substr(0, sp2));
    auto sub = trimView(rest.substr(sp2 + 1));
    if (!sub.empty())
    {
      attr.subtype = std::string(sub);
    }
  }
  return attr;
}

inline ExtMapAttribute parseExtMap(std::string_view value)
{
  ExtMapAttribute attr;
  auto sp = value.find(' ');
  if (sp == std::string_view::npos)
  {
    return attr;
  }
  auto idPart = value.substr(0, sp);
  auto rest = value.substr(sp + 1);

  auto slash = idPart.find('/');
  if (slash != std::string_view::npos)
  {
    if (auto id = parseUint16(idPart.substr(0, slash)))
    {
      attr.id = *id;
    }
    if (auto dir = directionFromString(idPart.substr(slash + 1)))
    {
      attr.direction = *dir;
    }
  }
  else
  {
    if (auto id = parseUint16(idPart))
    {
      attr.id = *id;
    }
  }

  auto sp2 = rest.find(' ');
  if (sp2 == std::string_view::npos)
  {
    attr.uri = std::string(rest);
  }
  else
  {
    attr.uri = std::string(rest.substr(0, sp2));
    auto ext = trimView(rest.substr(sp2 + 1));
    if (!ext.empty())
    {
      attr.extensionAttributes = std::string(ext);
    }
  }
  return attr;
}

inline SsrcAttribute parseSsrc(std::string_view value)
{
  SsrcAttribute attr;
  auto sp = value.find(' ');
  if (sp == std::string_view::npos)
  {
    return attr;
  }
  if (auto ssrc = parseUint32(value.substr(0, sp)))
  {
    attr.ssrc = *ssrc;
  }
  auto rest = value.substr(sp + 1);
  auto colon = rest.find(':');
  if (colon == std::string_view::npos)
  {
    attr.attributeName = std::string(rest);
  }
  else
  {
    attr.attributeName = std::string(rest.substr(0, colon));
    attr.attributeValue = std::string(rest.substr(colon + 1));
  }
  return attr;
}

inline SsrcGroupAttribute parseSsrcGroup(std::string_view value)
{
  SsrcGroupAttribute attr;
  std::istringstream iss{std::string(value)};
  std::string token;
  if (iss >> token)
  {
    attr.semantics = token;
  }
  while (iss >> token)
  {
    if (auto ssrc = parseUint32(token))
    {
      attr.ssrcs.push_back(*ssrc);
    }
  }
  return attr;
}

inline IceCandidate parseCandidate(std::string_view value)
{
  IceCandidate cand;
  std::istringstream iss{std::string(value)};
  std::string token;

  if (!(iss >> token)) return cand;
  cand.foundation = token;

  if (!(iss >> token)) return cand;
  if (auto c = parseUint8(token)) cand.component = *c;

  if (!(iss >> token)) return cand;
  if (auto t = iceTransportTypeFromString(token)) cand.transport = *t;

  if (!(iss >> token)) return cand;
  if (auto p = parseUint32(token)) cand.priority = *p;

  if (!(iss >> token)) return cand;
  cand.address = token;

  if (!(iss >> token)) return cand;
  if (auto p = parseUint16(token)) cand.port = *p;

  if (!(iss >> token)) return cand; // "typ"

  if (!(iss >> token)) return cand;
  if (auto t = iceCandidateTypeFromString(token)) cand.type = *t;

  while (iss >> token)
  {
    if (token == "raddr")
    {
      if (iss >> token) cand.relAddr = token;
    }
    else if (token == "rport")
    {
      if (iss >> token)
      {
        if (auto p = parseUint16(token)) cand.relPort = *p;
      }
    }
    else if (token == "tcptype")
    {
      if (iss >> token) cand.tcpType = token;
    }
    else
    {
      std::string extVal;
      if (iss >> extVal)
      {
        cand.extensions.emplace_back(token, extVal);
      }
    }
  }
  return cand;
}

inline FingerprintAttribute parseFingerprint(std::string_view value)
{
  FingerprintAttribute attr;
  auto sp = value.find(' ');
  if (sp == std::string_view::npos)
  {
    return attr;
  }
  attr.hashFunction = std::string(value.substr(0, sp));
  attr.fingerprint = std::string(trimView(value.substr(sp + 1)));
  return attr;
}

inline CryptoAttribute parseCrypto(std::string_view value)
{
  CryptoAttribute attr;
  std::istringstream iss{std::string(value)};
  std::string token;
  if (iss >> token)
  {
    if (auto t = parseUint32(token)) attr.tag = *t;
  }
  if (iss >> token) attr.suite = token;
  if (iss >> token) attr.keyParams = token;
  std::string rest;
  if (std::getline(iss >> std::ws, rest) && !rest.empty())
  {
    attr.sessionParams = rest;
  }
  return attr;
}

/// Parses an a=rtcp value (RFC 3605 §2.1) into RtcpAttribute.
///
/// Returns std::nullopt when the line is unusable. The port is mandatory —
/// `rtcp-attribute = "a=rtcp:" port [nettype SP addrtype SP address]` — and
/// RtcpAttribute::port is a plain uint16_t, so leaving it at its default would
/// fabricate RTCP port 0: an destination indistinguishable from a legitimate
/// `a=rtcp:0`, which the serializer would then emit as fact.
inline std::optional<RtcpAttribute> parseRtcp(std::string_view value)
{
  RtcpAttribute attr;
  std::istringstream iss{std::string(value)};
  std::string token;
  if (!(iss >> token))
  {
    return std::nullopt;
  }
  auto port = parseUint16(token);
  if (!port)
  {
    return std::nullopt;
  }
  attr.port = *port;
  std::string ntStr, atStr, addrStr;
  if (iss >> ntStr >> atStr >> addrStr)
  {
    // Store the address only alongside a recognised family. A half-populated
    // attribute (address present, family absent) names an RTCP destination the
    // serializer then drops silently — and RFC 3605 §2.1 gives the address
    // meaning only in company with its network and address type.
    auto nt = networkTypeFromString(ntStr);
    auto at = addressTypeFromString(atStr);
    if (nt && at)
    {
      attr.netType = *nt;
      attr.addrType = *at;
      attr.address = addrStr;
    }
  }
  return attr;
}

inline MsidAttribute parseMsid(std::string_view value)
{
  MsidAttribute attr;
  auto sp = value.find(' ');
  if (sp == std::string_view::npos)
  {
    attr.streamId = std::string(value);
  }
  else
  {
    attr.streamId = std::string(value.substr(0, sp));
    auto track = trimView(value.substr(sp + 1));
    if (!track.empty())
    {
      attr.trackId = std::string(track);
    }
  }
  return attr;
}

inline GroupAttribute parseGroup(std::string_view value)
{
  GroupAttribute attr;
  std::istringstream iss{std::string(value)};
  std::string token;
  if (iss >> token)
  {
    attr.semantics = token;
  }
  while (iss >> token)
  {
    attr.mids.push_back(token);
  }
  return attr;
}

inline std::vector<std::vector<SimulcastStream>> parseSimulcastStreams(std::string_view str)
{
  std::vector<std::vector<SimulcastStream>> result;
  while (!str.empty())
  {
    auto semi = str.find(';');
    auto group = semi != std::string_view::npos ? str.substr(0, semi) : str;
    std::vector<SimulcastStream> alts;
    while (!group.empty())
    {
      auto comma = group.find(',');
      auto token = comma != std::string_view::npos ? group.substr(0, comma) : group;
      token = trimView(token);
      if (!token.empty())
      {
        SimulcastStream s;
        if (token[0] == '~')
        {
          s.paused = true;
          token.remove_prefix(1);
        }
        s.rid = std::string(token);
        alts.push_back(std::move(s));
      }
      if (comma == std::string_view::npos) break;
      group = group.substr(comma + 1);
    }
    if (!alts.empty())
    {
      result.push_back(std::move(alts));
    }
    if (semi == std::string_view::npos) break;
    str = str.substr(semi + 1);
  }
  return result;
}

inline SimulcastAttribute parseSimulcast(std::string_view value)
{
  SimulcastAttribute attr;
  auto v = trimView(value);
  while (!v.empty())
  {
    auto token = firstToken(v);
    auto rest = restAfterSpace(v);
    if (token == "send" && !rest.empty())
    {
      auto nextKeyword = rest.find(" recv");
      auto streams = nextKeyword != std::string_view::npos
        ? rest.substr(0, nextKeyword) : rest;
      attr.sendStreams = parseSimulcastStreams(trimView(streams));
      if (nextKeyword != std::string_view::npos)
      {
        v = rest.substr(nextKeyword + 1);
      }
      else
      {
        break;
      }
    }
    else if (token == "recv" && !rest.empty())
    {
      auto nextKeyword = rest.find(" send");
      auto streams = nextKeyword != std::string_view::npos
        ? rest.substr(0, nextKeyword) : rest;
      attr.recvStreams = parseSimulcastStreams(trimView(streams));
      if (nextKeyword != std::string_view::npos)
      {
        v = rest.substr(nextKeyword + 1);
      }
      else
      {
        break;
      }
    }
    else
    {
      break;
    }
  }
  return attr;
}

inline RidAttribute parseRid(std::string_view value)
{
  RidAttribute attr;
  auto sp = value.find(' ');
  if (sp == std::string_view::npos)
  {
    attr.id = std::string(value);
    return attr;
  }
  attr.id = std::string(value.substr(0, sp));
  auto rest = value.substr(sp + 1);

  auto sp2 = rest.find(' ');
  auto dirStr = sp2 != std::string_view::npos ? rest.substr(0, sp2) : rest;
  if (auto d = ridDirectionFromString(dirStr))
  {
    attr.direction = *d;
  }

  if (sp2 == std::string_view::npos)
  {
    return attr;
  }
  auto params = rest.substr(sp2 + 1);

  while (!params.empty())
  {
    auto semi = params.find(';');
    auto token = semi != std::string_view::npos ? params.substr(0, semi) : params;
    token = trimView(token);
    if (!token.empty())
    {
      if (token.substr(0, 3) == "pt=")
      {
        auto ptList = token.substr(3);
        while (!ptList.empty())
        {
          auto comma = ptList.find(',');
          auto ptStr = comma != std::string_view::npos ? ptList.substr(0, comma) : ptList;
          if (auto pt = parseUint8(trimView(ptStr)))
          {
            attr.payloadTypes.push_back(*pt);
          }
          if (comma == std::string_view::npos) break;
          ptList = ptList.substr(comma + 1);
        }
      }
      else
      {
        auto eq = token.find('=');
        if (eq != std::string_view::npos)
        {
          attr.restrictions[std::string(token.substr(0, eq))] = std::string(token.substr(eq + 1));
        }
      }
    }
    if (semi == std::string_view::npos) break;
    params = params.substr(semi + 1);
  }
  return attr;
}

inline void dispatchSessionAttribute(
    std::string_view name, std::string_view value,
    SessionDescription& session,
    std::vector<ParseWarning>& warnings,
    std::size_t lineNum, bool strict, std::optional<ParseError>& error)
{
  if (name == AttributeConstants::kGroup)
  {
    session.groups.push_back(parseGroup(value));
  }
  else if (name == AttributeConstants::kIceUfrag)
  {
    if (session.iceUfrag.has_value() && strict)
    {
      error = ParseError{lineNum, "Duplicate a=ice-ufrag at session level"};
      return;
    }
    if (session.iceUfrag.has_value())
    {
      warnings.push_back({lineNum, "Duplicate a=ice-ufrag at session level, overwriting"});
    }
    session.iceUfrag = std::string(value);
  }
  else if (name == AttributeConstants::kIcePwd)
  {
    if (session.icePwd.has_value() && strict)
    {
      error = ParseError{lineNum, "Duplicate a=ice-pwd at session level"};
      return;
    }
    if (session.icePwd.has_value())
    {
      warnings.push_back({lineNum, "Duplicate a=ice-pwd at session level, overwriting"});
    }
    session.icePwd = std::string(value);
  }
  else if (name == AttributeConstants::kIceOptions)
  {
    std::istringstream iss{std::string(value)};
    std::string token;
    session.iceOptions.clear();
    while (iss >> token)
    {
      session.iceOptions.push_back(token);
    }
  }
  else if (name == AttributeConstants::kIceLite)
  {
    session.iceLite = true;
  }
  else if (name == AttributeConstants::kFingerprint)
  {
    session.fingerprints.push_back(parseFingerprint(value));
  }
  else if (name == AttributeConstants::kSetup)
  {
    if (session.setup.has_value() && strict)
    {
      error = ParseError{lineNum, "Duplicate a=setup at session level"};
      return;
    }
    if (session.setup.has_value())
    {
      warnings.push_back({lineNum, "Duplicate a=setup at session level, overwriting"});
    }
    if (auto role = setupRoleFromString(value))
    {
      session.setup = *role;
    }
  }
  else if (name == AttributeConstants::kExtmapAllowMixed)
  {
    session.extmapAllowMixed = true;
  }
  else if (auto dir = directionFromString(name))
  {
    // Session-level direction (RFC 4566 §5/§6). Captured as a typed field, not
    // a GenericAttribute, so effectiveDirection() can fold it down and the
    // serializer emits it exactly once at session scope (no double-store).
    if (session.direction.has_value() && strict)
    {
      error = ParseError{lineNum, "Duplicate session-level direction attribute"};
      return;
    }
    if (session.direction.has_value())
    {
      warnings.push_back({lineNum, "Duplicate session-level direction attribute, overwriting"});
    }
    session.direction = *dir;
  }
  else
  {
    GenericAttribute ga;
    ga.name = std::string(name);
    if (!value.empty())
    {
      ga.value = std::string(value);
    }
    session.attributes.push_back(std::move(ga));
  }
}

inline void dispatchMediaAttribute(
    std::string_view name, std::string_view value,
    MediaDescription& media,
    std::vector<ParseWarning>& warnings,
    std::size_t lineNum, bool strict, std::optional<ParseError>& error)
{
  if (name == AttributeConstants::kRtpmap)
  {
    media.rtpMaps.push_back(parseRtpMap(value));
  }
  else if (name == AttributeConstants::kFmtp)
  {
    media.fmtps.push_back(parseFmtp(value));
  }
  else if (name == AttributeConstants::kRtcpFb)
  {
    media.rtcpFeedbacks.push_back(parseRtcpFb(value));
  }
  else if (name == AttributeConstants::kExtmap)
  {
    media.extMaps.push_back(parseExtMap(value));
  }
  else if (name == AttributeConstants::kSsrc)
  {
    media.ssrcs.push_back(parseSsrc(value));
  }
  else if (name == AttributeConstants::kSsrcGroup)
  {
    media.ssrcGroups.push_back(parseSsrcGroup(value));
  }
  else if (name == AttributeConstants::kRtcp)
  {
    // An unusable a=rtcp is left unset rather than stored as port 0.
    if (auto rtcp = parseRtcp(value))
    {
      media.rtcp = std::move(rtcp);
    }
  }
  else if (name == AttributeConstants::kPtime)
  {
    if (auto v = parseUint32(value)) media.ptime = *v;
  }
  else if (name == AttributeConstants::kMaxptime)
  {
    if (auto v = parseUint32(value)) media.maxptime = *v;
  }
  else if (name == AttributeConstants::kFramerate)
  {
    if (auto v = parseDouble(value)) media.framerate = *v;
  }
  else if (name == AttributeConstants::kMid)
  {
    if (media.mid.has_value() && strict)
    {
      error = ParseError{lineNum, "Duplicate a=mid"};
      return;
    }
    if (media.mid.has_value())
    {
      warnings.push_back({lineNum, "Duplicate a=mid, overwriting"});
    }
    media.mid = std::string(value);
  }
  else if (name == AttributeConstants::kMsid)
  {
    media.msid.push_back(parseMsid(value));
  }
  else if (name == AttributeConstants::kIceUfrag)
  {
    if (media.iceUfrag.has_value() && strict)
    {
      error = ParseError{lineNum, "Duplicate a=ice-ufrag"};
      return;
    }
    if (media.iceUfrag.has_value())
    {
      warnings.push_back({lineNum, "Duplicate a=ice-ufrag, overwriting"});
    }
    media.iceUfrag = std::string(value);
  }
  else if (name == AttributeConstants::kIcePwd)
  {
    if (media.icePwd.has_value() && strict)
    {
      error = ParseError{lineNum, "Duplicate a=ice-pwd"};
      return;
    }
    if (media.icePwd.has_value())
    {
      warnings.push_back({lineNum, "Duplicate a=ice-pwd, overwriting"});
    }
    media.icePwd = std::string(value);
  }
  else if (name == AttributeConstants::kIceOptions)
  {
    std::istringstream iss{std::string(value)};
    std::string token;
    media.iceOptions.clear();
    while (iss >> token)
    {
      media.iceOptions.push_back(token);
    }
  }
  else if (name == AttributeConstants::kCandidate)
  {
    media.candidates.push_back(parseCandidate(value));
  }
  else if (name == AttributeConstants::kEndOfCandidates)
  {
    media.endOfCandidates = true;
  }
  else if (name == AttributeConstants::kFingerprint)
  {
    media.fingerprints.push_back(parseFingerprint(value));
  }
  else if (name == AttributeConstants::kSetup)
  {
    if (media.setup.has_value() && strict)
    {
      error = ParseError{lineNum, "Duplicate a=setup"};
      return;
    }
    if (media.setup.has_value())
    {
      warnings.push_back({lineNum, "Duplicate a=setup, overwriting"});
    }
    if (auto role = setupRoleFromString(value))
    {
      media.setup = *role;
    }
  }
  else if (name == AttributeConstants::kCrypto)
  {
    media.crypto.push_back(parseCrypto(value));
  }
  else if (name == AttributeConstants::kRtcpMux)
  {
    media.rtcpMux = true;
  }
  else if (name == AttributeConstants::kRtcpMuxOnly)
  {
    media.rtcpMuxOnly = true;
  }
  else if (name == AttributeConstants::kRtcpRsize)
  {
    media.rtcpRsize = true;
  }
  else if (name == AttributeConstants::kExtmapAllowMixed)
  {
    media.extmapAllowMixed = true;
  }
  else if (auto dir = directionFromString(name))
  {
    // Media-level direction (RFC 4566 §6). Uses the same case-insensitive helper
    // as the session-level branch so both levels resolve identically. Duplicate
    // handling mirrors the media-level a=setup/ice-ufrag pattern.
    if (media.direction.has_value() && strict)
    {
      error = ParseError{lineNum, "Duplicate media-level direction attribute"};
      return;
    }
    if (media.direction.has_value())
    {
      warnings.push_back({lineNum, "Duplicate media-level direction attribute, overwriting"});
    }
    media.direction = *dir;
  }
  else if (name == AttributeConstants::kSctpPort)
  {
    if (auto v = parseUint16(value)) media.sctpPort = *v;
  }
  else if (name == AttributeConstants::kMaxMessageSize)
  {
    if (auto v = parseUint32(value)) media.maxMessageSize = *v;
  }
  else if (name == AttributeConstants::kSimulcast)
  {
    media.simulcast = parseSimulcast(value);
  }
  else if (name == AttributeConstants::kRid)
  {
    media.rids.push_back(parseRid(value));
  }
  else
  {
    GenericAttribute ga;
    ga.name = std::string(name);
    if (!value.empty())
    {
      ga.value = std::string(value);
    }
    media.genericAttributes.push_back(std::move(ga));
  }
}

/// Single source for the malformed-m= diagnostic, shared by the doParse and
/// parseMediaSection rejection sites so the two messages cannot drift.
inline constexpr const char* kMalformedMLineError =
  "Malformed m= line: RFC 4566 §5.14 requires "
  "<media> <port> <proto> 1*(SP <fmt>)";

/// Parses an m= line value (the text after "m="). Returns std::nullopt when the
/// line is malformed per RFC 4566 §5.14 `m=<media> <port> <proto> 1*(SP <fmt>)` —
/// either fewer than the three mandatory <media> <port> <proto> components, or
/// zero <fmt> tokens — so the caller can reject it rather than admit a degenerate
/// section that would serialize to an RFC-invalid m= line. A section with an
/// unrecognized (but present) <media> or <proto> token is NOT malformed: it parses
/// to the UNKNOWN sentinel with the exact wire token preserved on
/// rawMediaType/rawProtocol.
inline std::optional<MediaDescription> parseMediaLine(std::string_view value)
{
  MediaDescription md;
  std::istringstream iss{std::string(value)};
  std::string mediaStr, portStr, protoStr;
  if (!(iss >> mediaStr >> portStr >> protoStr))
  {
    return std::nullopt;
  }

  if (auto mt = mediaTypeFromString(mediaStr))
  {
    md.mediaType = *mt;
  }
  else
  {
    md.mediaType = MediaType::UNKNOWN;
    md.rawMediaType = mediaStr;
  }

  // RFC 4566 §5.14: <port> is a number (optionally "<port>/<number of ports>").
  // A non-numeric, out-of-range, or missing <port> — or a present-but-
  // unparseable /<n> count — is a malformed m= line: return nullopt so the whole
  // parse is rejected (in BOTH strict and lenient modes), rather than silently
  // coercing the port to its 0 default (which masquerades as an RFC 3264 §8.2
  // stream removal) or dropping the count. The reject keys off parse FAILURE
  // (parseUint16 == nullopt), NEVER off the parsed value being 0 — an explicit
  // "0" parses successfully and remains a legitimate removal. Mirrors the
  // parseConnection reject idiom (if (!ttl || !num) return nullopt).
  //
  // <number of ports> caveat: the count is parsed with parseUint16, an
  // intentional sane engineering cap that is NARROWER than the RFC 4566 §5.14
  // ABNF (`integer` is unbounded) — a count > 65535 is rejected. Conversely the
  // count half currently TOLERATES `/0` and leading zeros, which the ABNF
  // (`integer = POS-DIGIT *DIGIT`, i.e. >= 1, no leading zero) forbids; that
  // count>=1 semantic validation is deliberately out of scope here and tracked
  // as backlog 2026-09-02-2. Only parse FAILURE of the count is rejected here.
  auto slash = portStr.find('/');
  if (slash != std::string::npos)
  {
    auto p = parseUint16(std::string_view(portStr).substr(0, slash));
    auto n = parseUint16(std::string_view(portStr).substr(slash + 1));
    if (!p || !n)
    {
      return std::nullopt;
    }
    md.port = *p;
    md.numberOfPorts = *n;
  }
  else
  {
    auto p = parseUint16(portStr);
    if (!p)
    {
      return std::nullopt;
    }
    md.port = *p;
  }

  if (auto tp = transportProtocolFromString(protoStr))
  {
    md.protocol = *tp;
  }
  else
  {
    md.protocol = TransportProtocol::UNKNOWN;
    md.rawProtocol = protoStr;
  }

  std::string fmt;
  while (iss >> fmt)
  {
    md.formats.push_back(fmt);
  }

  // RFC 4566 §5.14: m=<media> <port> <proto> 1*(SP <fmt>). A zero-<fmt> line is
  // malformed for an ACTIVE stream (port != 0) — reject it (nullopt) so it never
  // serializes to an RFC-invalid fmt-less m= line. A zero-<fmt> line with port 0
  // is TOLERATED: it is the RFC 3264 §8.2 stream-REMOVAL form some endpoints emit
  // (`m=<media> 0 <proto>`), and dropping it would silently defeat the removal.
  // Such a removal round-trips as-is (port 0, empty fmt) and is never an active
  // stream, so no media flows.
  if (md.formats.empty() && md.port != 0)
  {
    return std::nullopt;
  }
  return md;
}

inline ParseResult<SessionDescription> doParse(
    std::string_view sdpText, const SdpParserOptions& options)
{
  ParseResult<SessionDescription> result;
  result.value = SessionDescription{};
  auto& session = *result.value;

  auto lines = splitLines(sdpText);
  if (lines.empty())
  {
    result.value.reset();
    result.error = ParseError{0, "Empty SDP"};
    return result;
  }

  bool hasVersion = false;
  bool hasOrigin = false;
  bool hasSessionName = false;
  bool hasTiming = false;
  bool inMedia = false;

  for (std::size_t i = 0; i < lines.size(); ++i)
  {
    std::size_t lineNum = i + 1;
    auto line = lines[i];

    if (line.empty())
    {
      continue;
    }

    // RFC 4566 5.3 / RFC 3264 5: "s= " (whitespace-only text) is the recommended
    // unnamed-session form. Keep that value verbatim instead of trimming it to "".
    const std::size_t firstText = line.find_first_not_of(" \t");
    const std::string_view unindented =
      firstText == std::string_view::npos ? std::string_view{} : line.substr(firstText);
    const bool blankSessionLine = unindented.size() > 2 && unindented[0] == 's' &&
                                  unindented[1] == '=' && trimView(unindented.substr(2)).empty();
    if (!options.strict)
    {
      line = trimView(line);
    }
    // Strict: for an unindented blank s= line the trailing whitespace is the text itself.
    else if (!(blankSessionLine && unindented.size() == line.size()) && line != trimView(line))
    {
      result.value.reset();
      result.error = ParseError{lineNum, "Leading/trailing whitespace in strict mode"};
      return result;
    }

    if (line.empty())
    {
      continue;
    }

    if (line.size() > options.maxLineLength)
    {
      if (options.strict)
      {
        result.value.reset();
        result.error = ParseError{lineNum, "Line exceeds maxLineLength"};
        return result;
      }
      result.warnings.push_back({lineNum, "Line exceeds maxLineLength, skipping"});
      continue;
    }

    char type;
    std::string_view val;
    if (!parseLineTypeValue(line, type, val))
    {
      if (options.strict)
      {
        result.value.reset();
        result.error = ParseError{lineNum, "Malformed line: missing type=value format"};
        return result;
      }
      result.warnings.push_back({lineNum, "Malformed line, skipping"});
      continue;
    }

    if (type == 'm')
    {
      if (session.mediaDescriptions.size() >= options.maxMediaSections)
      {
        result.value.reset();
        result.error = ParseError{lineNum, "Exceeded maxMediaSections limit"};
        return result;
      }
      auto parsed = parseMediaLine(val);
      if (!parsed)
      {
        // A malformed m= line (missing <media>/<port>/<proto>, or zero <fmt> —
        // RFC 4566 §5.14) is a HARD ERROR in BOTH strict and lenient modes, like
        // the maxMediaSections limit above. It is not a salvageable attribute:
        // dropping just the section would reduce the m= count and desync RFC 3264
        // §6 positional offer/answer correspondence (and BUNDLE mid association),
        // so the whole parse fails and the caller rejects the offer wholesale
        // rather than answering a subset.
        result.value.reset();
        result.error = ParseError{lineNum, kMalformedMLineError};
        return result;
      }
      session.mediaDescriptions.push_back(std::move(*parsed));
      inMedia = true;
      continue;
    }

    if (inMedia)
    {
      auto& media = session.mediaDescriptions.back();
      switch (type)
      {
        case 'c':
        {
          // Parse BEFORE the duplicate check: a malformed second c= replaces
          // nothing, so reporting it as a duplicate would name the wrong cause.
          auto conn = parseConnection(val);
          if (!conn)
          {
            if (options.strict)
            {
              result.value.reset();
              result.error = ParseError{lineNum, "Malformed c= line"};
              return result;
            }
            // Leave the media-level c= unset (unless an earlier valid one is
            // held) so the session-level c= can fold down.
            result.warnings.push_back({lineNum, "Malformed c= line, skipping"});
            break;
          }
          // §5.7 permits repeated MEDIA-level c= lines for layered multicast, so
          // this is legal SDP that the one-c=-per-level model cannot represent.
          // Warn in both modes rather than rejecting a conformant description.
          if (media.connection.has_value())
          {
            result.warnings.push_back(
              {lineNum, "Multiple media-level c= lines (layered multicast, "
                        "RFC 4566 5.7) are not representable; keeping the first"});
            break;
          }
          media.connection = std::move(conn);
          break;
        }
        case 'b':
          if (auto bw = parseBandwidth(val))
          {
            media.bandwidths.push_back(*bw);
          }
          break;
        case 'k':
          media.encryptionKey = std::string(val);
          break;
        case 'a':
        {
          auto [aName, aValue] = splitAttrNameValue(val);
          dispatchMediaAttribute(aName, aValue, media,
              result.warnings, lineNum, options.strict, result.error);
          if (result.error)
          {
            result.value.reset();
            return result;
          }
          break;
        }
        default:
          if (options.strict)
          {
            result.value.reset();
            result.error = ParseError{lineNum,
                std::string("Unexpected line type '") + type + "' in media section"};
            return result;
          }
          result.warnings.push_back({lineNum,
              std::string("Unexpected line type '") + type + "' in media section, skipping"});
          break;
      }
    }
    else
    {
      switch (type)
      {
        case 'v':
          hasVersion = true;
          if (auto v = parseUint8(val))
          {
            session.version = *v;
            if (options.requireVersion && *v != 0)
            {
              if (options.strict)
              {
                result.value.reset();
                result.error = ParseError{lineNum, "SDP version must be 0"};
                return result;
              }
              result.warnings.push_back({lineNum, "SDP version is not 0"});
            }
          }
          break;
        case 'o':
        {
          // RFC 4566 §5.2 permits exactly one o=. Guard the duplicate BEFORE
          // parsing, keyed on hasOrigin (set only on a successful parse below),
          // so a second o= is rejected as a duplicate rather than re-parsed.
          if (hasOrigin)
          {
            if (options.strict)
            {
              result.value.reset();
              result.error = ParseError{lineNum, "Duplicate o= line"};
              return result;
            }
            result.warnings.push_back(
              {lineNum, "Duplicate o= line, keeping the first"});
            break;
          }
          auto parsed = parseOrigin(val);
          if (parsed.error != OriginParse::Error::None)
          {
            std::string msg;
            switch (parsed.error)
            {
              case OriginParse::Error::MalformedFields:
                msg = "Malformed o= line: expected 6 fields (RFC 4566 5.2)";
                break;
              case OriginParse::Error::UnsupportedNetType:
                msg = "Unsupported origin network type '" + parsed.offendingToken
                    + "' (RFC 4566 5.2; only IN modeled)";
                break;
              case OriginParse::Error::UnsupportedAddrType:
                msg = "Unsupported origin address type '" + parsed.offendingToken
                    + "' (RFC 4566 5.2; only IP4/IP6 modeled)";
                break;
              case OriginParse::Error::None:
                break;
            }
            // A present-but-malformed MANDATORY line: reject at the dispatch site
            // with the real cause and line. In lenient mode this stays fatal
            // whenever o= is required (parity with strict, and so the diagnostic
            // is the real cause rather than the presence gate's line-0 "Missing
            // required o= line"). Only when o= is NOT required is it skipped,
            // leaving origin unset (see requireOrigin gate below).
            if (options.strict || options.requireOrigin)
            {
              result.value.reset();
              result.error = ParseError{lineNum, msg};
              return result;
            }
            result.warnings.push_back({lineNum, msg + ", skipping"});
            break;
          }
          session.origin = std::move(parsed.value);
          hasOrigin = true;
          break;
        }
        case 's':
          hasSessionName = true;
          session.sessionName = blankSessionLine ? std::string(unindented.substr(2)) : std::string(val);
          break;
        case 'i':
          session.sessionInfo = std::string(val);
          break;
        case 'u':
          session.uri = std::string(val);
          break;
        case 'e':
          session.emailAddress = std::string(val);
          break;
        case 'p':
          session.phoneNumber = std::string(val);
          break;
        case 'c':
        {
          auto conn = parseConnection(val);
          if (!conn)
          {
            if (options.strict)
            {
              result.value.reset();
              result.error = ParseError{lineNum, "Malformed c= line"};
              return result;
            }
            result.warnings.push_back({lineNum, "Malformed c= line, skipping"});
            break;
          }
          // §5.7 forbids MULTIPLE ADDRESSES at session level as well as multiple
          // c= lines: "Multiple addresses or 'c=' lines MAY be specified on a
          // per-media basis only if they provide multicast addresses for
          // different layers ... They MUST NOT be specified for a session-level
          // 'c=' field." A <count> slash group IS multiple addresses. (A bare
          // <base>/<ttl> stays legal — RFC 4566 §5's own example uses it.)
          if (conn->numberOfAddresses.has_value())
          {
            if (options.strict)
            {
              result.value.reset();
              result.error = ParseError{
                lineNum, "Session-level c= with multiple addresses "
                         "(RFC 4566 5.7 MUST NOT)"};
              return result;
            }
            result.warnings.push_back(
              {lineNum, "Session-level c= with multiple addresses is forbidden "
                        "(RFC 4566 5.7); dropping the address count"});
            conn->numberOfAddresses.reset();
          }
          // §5.7: multiple c= lines "MUST NOT be specified for a session-level
          // 'c=' field" — unlike the media level, this one really is illegal.
          if (session.connection.has_value())
          {
            if (options.strict)
            {
              result.value.reset();
              result.error = ParseError{lineNum, "Duplicate session-level c= line"};
              return result;
            }
            result.warnings.push_back(
              {lineNum, "Duplicate session-level c= line, keeping the first"});
            break;
          }
          session.connection = std::move(conn);
          break;
        }
        case 'b':
          if (auto bw = parseBandwidth(val))
          {
            session.bandwidths.push_back(*bw);
          }
          break;
        case 't':
        {
          hasTiming = true;
          TimeDescription td;
          auto sp = val.find(' ');
          if (sp != std::string_view::npos)
          {
            if (auto st = parseUint64(val.substr(0, sp))) td.startTime = *st;
            if (auto et = parseUint64(trimView(val.substr(sp + 1)))) td.stopTime = *et;
          }
          session.timeDescriptions.push_back(td);
          break;
        }
        case 'r':
        {
          if (!session.timeDescriptions.empty())
          {
            RepeatTime rt;
            std::istringstream riss{std::string(val)};
            std::string token;
            if (riss >> token) rt.repeatInterval = token;
            if (riss >> token) rt.activeDuration = token;
            while (riss >> token) rt.offsets.push_back(token);
            session.timeDescriptions.back().repeatTimes.push_back(std::move(rt));
          }
          break;
        }
        case 'z':
        {
          std::istringstream ziss{std::string(val)};
          std::string timeStr, offsetStr;
          while (ziss >> timeStr >> offsetStr)
          {
            session.zoneAdjustments.push_back({timeStr, offsetStr});
          }
          break;
        }
        case 'k':
          session.encryptionKey = std::string(val);
          break;
        case 'a':
        {
          auto [aName, aValue] = splitAttrNameValue(val);
          dispatchSessionAttribute(aName, aValue, session,
              result.warnings, lineNum, options.strict, result.error);
          if (result.error)
          {
            result.value.reset();
            return result;
          }
          break;
        }
        default:
          if (options.strict)
          {
            result.value.reset();
            result.error = ParseError{lineNum,
                std::string("Unexpected line type '") + type + "'"};
            return result;
          }
          result.warnings.push_back({lineNum,
              std::string("Unexpected line type '") + type + "', skipping"});
          break;
      }
    }
  }

  if (options.requireVersion && !hasVersion)
  {
    result.value.reset();
    result.error = ParseError{0, "Missing required v= line"};
    return result;
  }
  if (options.requireOrigin && !hasOrigin)
  {
    result.value.reset();
    result.error = ParseError{0, "Missing required o= line"};
    return result;
  }
  if (options.requireSessionName && !hasSessionName)
  {
    result.value.reset();
    result.error = ParseError{0, "Missing required s= line"};
    return result;
  }
  if (options.requireTiming && !hasTiming)
  {
    result.value.reset();
    result.error = ParseError{0, "Missing required t= line"};
    return result;
  }

  return result;
}

} // namespace detail

/// SDP text parser. All methods are static; the class is not instantiable.
struct SdpParser
{
  SdpParser() = delete;

  /// Parse SDP text with default options.
  static ParseResult<SessionDescription> parse(std::string_view sdpText)
  {
    return detail::doParse(sdpText, SdpParserOptions{});
  }

  /// Parse SDP text with explicit options.
  static ParseResult<SessionDescription> parse(
      std::string_view sdpText, const SdpParserOptions& options)
  {
    return detail::doParse(sdpText, options);
  }

  /// Parse a single media section (m= line and subsequent lines).
  ///
  /// The m= header line itself is a HARD ERROR when malformed (missing/empty
  /// section, a non-m= first line, or a malformed m= line — e.g. a non-numeric
  /// port — yields kMalformedMLineError), exactly as in doParse. Only the
  /// SUBSEQUENT body lines are lenient: a malformed body line is reported as a
  /// warning and skipped, never an error. There is no strict mode for a
  /// standalone media section.
  static ParseResult<MediaDescription> parseMediaSection(std::string_view text)
  {
    ParseResult<MediaDescription> result;
    auto lines = detail::splitLines(text);
    if (lines.empty())
    {
      result.error = ParseError{0, "Empty media section"};
      return result;
    }

    char type;
    std::string_view val;
    if (!detail::parseLineTypeValue(lines[0], type, val) || type != 'm')
    {
      result.error = ParseError{1, "First line is not an m= line"};
      return result;
    }

    auto parsedMedia = detail::parseMediaLine(val);
    if (!parsedMedia)
    {
      result.error = ParseError{1, detail::kMalformedMLineError};
      return result;
    }
    auto media = std::move(*parsedMedia);
    std::optional<ParseError> dispatchError;

    for (std::size_t i = 1; i < lines.size(); ++i)
    {
      auto line = detail::trimView(lines[i]);
      if (line.empty()) continue;

      if (!detail::parseLineTypeValue(line, type, val))
      {
        result.warnings.push_back({i + 1, "Malformed line, skipping"});
        continue;
      }

      switch (type)
      {
        case 'c':
        {
          auto conn = detail::parseConnection(val);
          if (!conn)
          {
            result.warnings.push_back({i + 1, "Malformed c= line, skipping"});
            break;
          }
          if (media.connection.has_value())
          {
            result.warnings.push_back(
              {i + 1, "Multiple media-level c= lines (layered multicast, "
                      "RFC 4566 5.7) are not representable; keeping the first"});
            break;
          }
          media.connection = std::move(conn);
          break;
        }
        case 'b':
          if (auto bw = detail::parseBandwidth(val))
          {
            media.bandwidths.push_back(*bw);
          }
          break;
        case 'i':
          result.warnings.push_back({i + 1, "Media-level i= line not stored, skipping"});
          break;
        case 'k':
          media.encryptionKey = std::string(val);
          break;
        case 'a':
        {
          auto [aName, aValue] = detail::splitAttrNameValue(val);
          detail::dispatchMediaAttribute(aName, aValue, media,
              result.warnings, i + 1, false, dispatchError);
          if (dispatchError)
          {
            result.error = std::move(dispatchError);
            return result;
          }
          break;
        }
        default:
          result.warnings.push_back({i + 1,
              std::string("Unexpected line type '") + type + "', skipping"});
          break;
      }
    }

    result.value = std::move(media);
    return result;
  }

  /// Parse a single a= line into a GenericAttribute (name + optional value).
  static GenericAttribute parseAttribute(std::string_view line)
  {
    auto trimmed = detail::trimView(line);
    if (trimmed.size() >= 2 && trimmed[0] == 'a' && trimmed[1] == '=')
    {
      trimmed = trimmed.substr(2);
    }
    auto [name, value] = detail::splitAttrNameValue(trimmed);
    GenericAttribute ga;
    ga.name = std::string(name);
    if (!value.empty())
    {
      ga.value = std::string(value);
    }
    return ga;
  }
};

} // namespace sdp
} // namespace iora
