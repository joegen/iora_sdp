#pragma once

/// @file offer_answer.hpp
/// @brief Stateless offer/answer utility functions for SDP operations.

#include <algorithm>
#include <charconv>
#include <cstdint>
#include <optional>
#include <random>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "iora/sdp/sdp_parser.hpp"
#include "iora/sdp/sdp_serializer.hpp"
#include "iora/sdp/session_description.hpp"

namespace iora {
namespace sdp {

/// Options for creating an SDP offer.
struct OfferOptions
{
  bool audio = true;
  bool video = true;
  bool dataChannel = false;
  std::optional<std::string> iceUfrag;
  std::optional<std::string> icePwd;
  std::optional<FingerprintAttribute> fingerprint;
  bool bundlePolicy = true;
  bool rtcpMux = true;
  SetupRole dtlsSetup = SetupRole::ACTPASS;

  bool operator==(const OfferOptions& other) const noexcept
  {
    return audio == other.audio
        && video == other.video
        && dataChannel == other.dataChannel
        && iceUfrag == other.iceUfrag
        && icePwd == other.icePwd
        && fingerprint == other.fingerprint
        && bundlePolicy == other.bundlePolicy
        && rtcpMux == other.rtcpMux
        && dtlsSetup == other.dtlsSetup;
  }

  bool operator!=(const OfferOptions& other) const noexcept
  {
    return !(*this == other);
  }
};

/// Options for creating an SDP answer.
struct AnswerOptions
{
  std::optional<std::string> iceUfrag;
  std::optional<std::string> icePwd;
  std::optional<FingerprintAttribute> fingerprint;
  SetupRole dtlsSetup = SetupRole::ACTIVE;
  /// The answerer's OWN media capabilities. When set, createAnswer negotiates
  /// against the offer and emits the ANSWERER's rtpMaps / fmtps / rtcpFeedbacks
  /// (intersected with the offer) plus the URI-intersected extMaps — never a
  /// verbatim echo of the offerer's attributes (RFC 3264 §6; RFC 7587 §7.1).
  std::optional<MediaDescription> supportedMedia;
  std::vector<MediaType> rejectMediaTypes;

  bool operator==(const AnswerOptions& other) const noexcept
  {
    return iceUfrag == other.iceUfrag
        && icePwd == other.icePwd
        && fingerprint == other.fingerprint
        && dtlsSetup == other.dtlsSetup
        && supportedMedia == other.supportedMedia
        && rejectMediaTypes == other.rejectMediaTypes;
  }

  bool operator!=(const AnswerOptions& other) const noexcept
  {
    return !(*this == other);
  }
};

/// Options for creating a transceiver media section.
struct TransceiverOptions
{
  std::string mid;
  Direction direction = Direction::SENDRECV;
  TransportProtocol protocol = TransportProtocol::UDP_TLS_RTP_SAVPF;
  std::optional<std::string> iceUfrag;
  std::optional<std::string> icePwd;
  std::optional<FingerprintAttribute> fingerprint;
  SetupRole setup = SetupRole::ACTPASS;
  std::optional<MsidAttribute> msid;

  bool operator==(const TransceiverOptions& other) const noexcept
  {
    return mid == other.mid
        && direction == other.direction
        && protocol == other.protocol
        && iceUfrag == other.iceUfrag
        && icePwd == other.icePwd
        && fingerprint == other.fingerprint
        && setup == other.setup
        && msid == other.msid;
  }

  bool operator!=(const TransceiverOptions& other) const noexcept
  {
    return !(*this == other);
  }
};

/// Options for creating a data channel media section.
struct DataChannelOptions
{
  std::string mid;
  std::uint16_t sctpPort = 5000;
  std::uint32_t maxMessageSize = 262144;
  std::optional<std::string> iceUfrag;
  std::optional<std::string> icePwd;
  std::optional<FingerprintAttribute> fingerprint;
  SetupRole setup = SetupRole::ACTPASS;

  bool operator==(const DataChannelOptions& other) const noexcept
  {
    return mid == other.mid
        && sctpPort == other.sctpPort
        && maxMessageSize == other.maxMessageSize
        && iceUfrag == other.iceUfrag
        && icePwd == other.icePwd
        && fingerprint == other.fingerprint
        && setup == other.setup;
  }

  bool operator!=(const DataChannelOptions& other) const noexcept
  {
    return !(*this == other);
  }
};

/// The answer to a peer's re-offer, built from this UA's own last offer
/// (OfferAnswer::answerReofferFromOwnOffer).
struct ReofferAnswer
{
  /// Equal to ownOffer when differsFromOwnOffer is false; otherwise ownOffer
  /// narrowed to what the re-offer kept (RFC 3264 §6, §8), with the
  /// o= version raised by one.
  SessionDescription answer;
  /// false: ownOffer already answers the re-offer as it is; send ownOffer's
  /// stored bytes unchanged.
  bool differsFromOwnOffer = false;

  bool operator==(const ReofferAnswer& other) const noexcept
  {
    return answer == other.answer
        && differsFromOwnOffer == other.differsFromOwnOffer;
  }

  bool operator!=(const ReofferAnswer& other) const noexcept
  {
    return !(*this == other);
  }
};

/// Stateless offer/answer utility functions for SDP operations.
/// All methods are static — the struct is non-instantiable.
struct OfferAnswer
{
  OfferAnswer() = delete;

  /// A valid, freshly-minted origin for an INITIAL offer/answer: the default
  /// Origin (username "-", IN, IP4, address "0.0.0.0") with a random sess-id and
  /// sess-version "1". Shared by createOffer/createAnswer so the minting
  /// invariant has one home. NOTE: this is initial-offer scaffolding — a re-offer
  /// within an existing session (RFC 3264 §8) must keep the same sess-id and use
  /// a GREATER sess-version: use nextSessionVersion for the +1, and
  /// answerReofferFromOwnOffer to answer a re-offer from this UA's own last offer.
  static Origin freshOrigin()
  {
    Origin o;
    std::random_device rd;
    std::mt19937_64 gen(rd());
    std::uniform_int_distribution<std::uint64_t> dist;
    o.sessId = std::to_string(dist(gen));
    o.sessVersion = "1";
    return o;
  }

  /// Text compare: true when the two SDP texts are equal once their o= lines are
  /// left out. Lines are split by detail::splitLines (CRLF, LF, or a bare CR when
  /// no LF follows), empty lines are skipped, lines that start with 'o=' are
  /// dropped, and the other lines are compared in order, byte for byte (RFC 4028
  /// §7.4; RFC 3264 §8). It does not check that the texts are valid SDP.
  static bool equalIgnoringOriginLine(std::string_view first, std::string_view second)
  {
    auto keptLines = [](std::string_view text)
    {
      std::vector<std::string_view> kept;
      for (auto line : detail::splitLines(text))
      {
        if (line.empty())
        {
          continue;
        }
        if (isOriginLine(line))
        {
          continue;
        }
        kept.push_back(line);
      }
      return kept;
    };
    return keptLines(first) == keptLines(second);
  }

  /// Adds one to an o= sess-version, a decimal digit string of any length
  /// (RFC 4566 §5.2, §9: 1*DIGIT, no bound). Works on the digits, with carry, and
  /// never converts to an integer. Returns std::nullopt when the input is not
  /// 1*DIGIT.
  static std::optional<std::string> nextSessionVersion(std::string_view version)
  {
    if (version.empty())
    {
      return std::nullopt;
    }
    for (char c : version)
    {
      if (c < '0' || c > '9')
      {
        return std::nullopt;
      }
    }
    std::string result(version);
    for (std::size_t i = result.size(); i > 0; --i)
    {
      if (result[i - 1] == '9')
      {
        result[i - 1] = '0';
        continue;
      }
      ++result[i - 1];
      return result;
    }
    result.insert(result.begin(), '1');
    return result;
  }

  /// Returns the SDP text to send in place of body, so that it continues the
  /// origin of previousSent, the last SDP sent in the session (RFC 3264 §8;
  /// RFC 6337 §5.2.5). When body equals previousSent apart from the o= line
  /// (equalIgnoringOriginLine), the result is previousSent itself, byte for byte.
  /// Otherwise the result is body with its o= line replaced by previousSent's
  /// username, sess-id, nettype, addrtype and address and the next sess-version
  /// (nextSessionVersion), written as SdpSerializer writes an o= line; every other
  /// byte of body is kept. An o= line is a line that starts with "o=". Returns
  /// std::nullopt when either text does not have exactly one o= line, when
  /// previousSent's o= line does not have six fields, or, for a changed body,
  /// when SdpParser would reject previousSent's o= line.
  static std::optional<std::string> continueOrigin(std::string_view body,
                                                   std::string_view previousSent)
  {
    auto onlyOriginLine = [](std::string_view text) -> std::optional<std::string_view>
    {
      std::optional<std::string_view> found;
      for (auto line : detail::splitLines(text))
      {
        if (!isOriginLine(line))
        {
          continue;
        }
        if (found)
        {
          return std::nullopt;
        }
        found = line;
      }
      return found;
    };
    const auto bodyOrigin = onlyOriginLine(body);
    const auto previousOrigin = onlyOriginLine(previousSent);
    if (!bodyOrigin || !previousOrigin)
    {
      return std::nullopt;
    }
    const std::string_view previousValue = previousOrigin->substr(2);
    if (!detail::originFields(previousValue))
    {
      return std::nullopt;
    }
    if (equalIgnoringOriginLine(body, previousSent))
    {
      return std::string(previousSent);
    }

    auto parsed = detail::parseOrigin(previousValue);
    if (parsed.error != detail::OriginParse::Error::None || !parsed.value)
    {
      return std::nullopt;
    }
    auto next = nextSessionVersion(parsed.value->sessVersion);
    if (!next)
    {
      return std::nullopt;
    }
    Origin origin = *parsed.value;
    origin.sessVersion = *next;

    const std::string line = detail::serializeOrigin(origin, std::string{});
    const auto offset = static_cast<std::size_t>(bodyOrigin->data() - body.data());
    std::string result;
    result.reserve(body.size() - bodyOrigin->size() + line.size());
    result.append(body.substr(0, offset));
    result += line;
    result.append(body.substr(offset + bodyOrigin->size()));
    return result;
  }

  /// Builds an RFC 3264 answer to a peer's re-offer of an unchanged session from
  /// this UA's own last offer in that session (RFC 3264 §8), by narrowing the
  /// own offer to what the re-offer kept. Returns std::nullopt when the re-offer
  /// does not fit the own offer or a rule cannot decide (the caller should
  /// reject the re-offer, for example with SIP 488).
  static std::optional<ReofferAnswer> answerReofferFromOwnOffer(
      const SessionDescription& reoffer, const SessionDescription& ownOffer)
  {
    // S1 (RA-SC-8): the answer keeps ownOffer's origin, so one must exist.
    if (!ownOffer.origin.has_value())
    {
      return std::nullopt;
    }

    // S2: a BUNDLE re-offer is not answered here (NR-9, RA-SC-9); session-level
    // capability negotiation or key management in ownOffer is not answer-neutral
    // (RA-SC-17 (ii)).
    for (const auto& group : reoffer.groups)
    {
      if (detail::iequals(group.semantics, "BUNDLE"))
      {
        return std::nullopt;
      }
    }
    if (hasReofferBlockingAttribute(ownOffer.attributes, false))
    {
      return std::nullopt;
    }

    // S3 (NR-1, RA-SC-13): same m-line count and media type at each index; on a
    // line the re-offer keeps, the same protocol and a consistent mid.
    const std::size_t lineCount = ownOffer.mediaDescriptions.size();
    if (reoffer.mediaDescriptions.size() != lineCount)
    {
      return std::nullopt;
    }
    for (std::size_t i = 0; i < lineCount; ++i)
    {
      const auto& own = ownOffer.mediaDescriptions[i];
      const auto& re = reoffer.mediaDescriptions[i];
      if (own.mediaType != re.mediaType
          || (own.mediaType == MediaType::UNKNOWN && own.rawMediaType != re.rawMediaType))
      {
        return std::nullopt;
      }
      if (re.port == 0)
      {
        continue;
      }
      if (own.protocol != re.protocol
          || (own.protocol == TransportProtocol::UNKNOWN && own.rawProtocol != re.rawProtocol))
      {
        return std::nullopt;
      }
      if (re.mid.has_value() && (!own.mid.has_value() || *own.mid != *re.mid))
      {
        return std::nullopt;
      }
    }

    // S4.
    SessionDescription answer = ownOffer;

    struct LineResult
    {
      bool rejected = false;
      Direction direction = Direction::SENDRECV;
      std::optional<SetupRole> setupRole;
    };
    std::vector<LineResult> results(lineCount);
    const auto effectiveSetup = [](const MediaDescription& line, const SessionDescription& sdp)
    {
      return line.setup.has_value() ? line.setup : sdp.setup;
    };

    // S5: per line.
    for (std::size_t i = 0; i < lineCount; ++i)
    {
      const auto& own = ownOffer.mediaDescriptions[i];
      const auto& re = reoffer.mediaDescriptions[i];
      auto& out = answer.mediaDescriptions[i];
      auto& result = results[i];

      // S5a (NR-2, RA-SC-15 (b)).
      if (re.port == 0)
      {
        if (own.port != 0)
        {
          out = rejectedAnswerMedia(re);
        }
        result.rejected = true;
        continue;
      }

      // S5b (RA-SC-2, RA-SC-18).
      if (own.port == 0 || own.mediaType == MediaType::IMAGE)
      {
        return std::nullopt;
      }

      // S5c (NR-3, RA-SC-1, RA-SC-10, RA-SC-15 (a), RA-SC-20).
      std::vector<std::pair<std::string, std::string>> chosenBy;
      if (!answerReofferFormats(own, re, out, chosenBy))
      {
        return std::nullopt;
      }

      // S5d (NR-5, RA-SC-5).
      if (!own.crypto.empty())
      {
        if (re.crypto.empty())
        {
          out.crypto.clear();
        }
        else
        {
          std::optional<CryptoAttribute> picked;
          for (const auto& reCrypto : re.crypto)
          {
            const auto match = std::find_if(own.crypto.begin(), own.crypto.end(),
                [&](const CryptoAttribute& ownCrypto)
                {
                  return ownCrypto.tag == reCrypto.tag
                      && detail::iequals(ownCrypto.suite, reCrypto.suite);
                });
            if (match != own.crypto.end())
            {
              picked = *match;
              break;
            }
          }
          if (!picked.has_value())
          {
            return std::nullopt;
          }
          out.crypto = {*picked};
        }
      }

      // S5e (NR-7 media level, RA-SC-7, RA-SC-17, RA-SC-19).
      if (re.simulcast.has_value() || !re.rids.empty())
      {
        return std::nullopt;
      }
      if (hasReofferBlockingAttribute(own.genericAttributes, true) || isBfcpLine(own))
      {
        return std::nullopt;
      }
      out.rtcpMux = own.rtcpMux && re.rtcpMux;
      out.rtcpMuxOnly = false;
      out.rtcpRsize = own.rtcpRsize && re.rtcpRsize;
      out.extMaps.erase(
        std::remove_if(out.extMaps.begin(), out.extMaps.end(),
          [&](const ExtMapAttribute& ownExt)
          {
            return std::none_of(re.extMaps.begin(), re.extMaps.end(),
              [&](const ExtMapAttribute& reExt) { return reExt.uri == ownExt.uri; });
          }),
        out.extMaps.end());
      out.extmapAllowMixed =
        own.extmapAllowMixed && (re.extmapAllowMixed || reoffer.extmapAllowMixed);
      out.simulcast.reset();
      out.rids.clear();
      filterReofferRtcpFeedback(re, chosenBy, out);

      // S5f (NR-6, RA-SC-3, RA-SC-14) and the a=tls-id rule.
      const std::optional<SetupRole> reSetup = effectiveSetup(re, reoffer);
      const std::optional<SetupRole> ownSetup = effectiveSetup(own, ownOffer);
      const bool ownIsDtls = !own.fingerprints.empty() || !ownOffer.fingerprints.empty();
      if (ownSetup.has_value())
      {
        if (!reSetup.has_value())
        {
          if (ownIsDtls)
          {
            return std::nullopt;
          }
        }
        else
        {
          SetupRole computed;
          switch (*reSetup)
          {
            case SetupRole::ACTIVE: computed = SetupRole::PASSIVE; break;
            case SetupRole::PASSIVE: computed = SetupRole::ACTIVE; break;
            default: return std::nullopt;
          }
          if (*ownSetup != SetupRole::ACTPASS && *ownSetup != computed)
          {
            return std::nullopt;
          }
          result.setupRole = computed;
        }
      }
      const auto isTlsId = [](const GenericAttribute& attribute)
      {
        return attribute.name == "tls-id";
      };
      if (std::none_of(re.genericAttributes.begin(), re.genericAttributes.end(), isTlsId))
      {
        out.genericAttributes.erase(
          std::remove_if(out.genericAttributes.begin(), out.genericAttributes.end(), isTlsId),
          out.genericAttributes.end());
      }

      // S5g (NR-4).
      const auto directions = intersectDirections(
        flipDirection(*reoffer.effectiveDirection(i)), *ownOffer.effectiveDirection(i));
      if (!directions.first)
      {
        result.direction = Direction::INACTIVE;
      }
      else
      {
        result.direction = directions.second.value_or(Direction::SENDRECV);
      }
    }

    // S6 (RA-SC-4): fold-down of the directions and the DTLS roles.
    bool directionsUnchanged = true;
    bool rolesUnchanged = true;
    for (std::size_t i = 0; i < lineCount; ++i)
    {
      if (results[i].rejected)
      {
        continue;
      }
      if (results[i].direction != *ownOffer.effectiveDirection(i))
      {
        directionsUnchanged = false;
      }
      const std::optional<SetupRole> ownSetup =
          effectiveSetup(ownOffer.mediaDescriptions[i], ownOffer);
      if (results[i].setupRole.has_value() && results[i].setupRole != ownSetup)
      {
        rolesUnchanged = false;
      }
    }
    if (!directionsUnchanged)
    {
      answer.direction.reset();
      for (std::size_t i = 0; i < lineCount; ++i)
      {
        if (!results[i].rejected)
        {
          answer.mediaDescriptions[i].direction = results[i].direction;
        }
      }
    }
    if (!rolesUnchanged)
    {
      answer.setup.reset();
      for (std::size_t i = 0; i < lineCount; ++i)
      {
        if (results[i].rejected)
        {
          continue;
        }
        answer.mediaDescriptions[i].setup = results[i].setupRole.has_value()
          ? results[i].setupRole
          : effectiveSetup(ownOffer.mediaDescriptions[i], ownOffer);
      }
    }

    // S7 (NR-7 session level, RA-SC-7, RA-SC-9, RA-SC-16).
    const auto namesLiveAnswerLine = [&](const std::string& mid)
    {
      for (std::size_t i = 0; i < lineCount; ++i)
      {
        const auto& line = answer.mediaDescriptions[i];
        if (!results[i].rejected && line.mid.has_value() && *line.mid == mid)
        {
          return true;
        }
      }
      return false;
    };
    answer.groups.clear();
    for (const auto& ownGroup : ownOffer.groups)
    {
      GroupAttribute kept;
      kept.semantics = ownGroup.semantics;
      for (const auto& mid : ownGroup.mids)
      {
        const bool inReofferGroup = std::any_of(reoffer.groups.begin(), reoffer.groups.end(),
            [&](const GroupAttribute& reGroup)
            {
              return detail::iequals(reGroup.semantics, ownGroup.semantics)
                  && std::find(reGroup.mids.begin(), reGroup.mids.end(), mid)
                         != reGroup.mids.end();
            });
        const bool alreadyKept =
            std::find(kept.mids.begin(), kept.mids.end(), mid) != kept.mids.end();
        if (inReofferGroup && !alreadyKept && namesLiveAnswerLine(mid))
        {
          kept.mids.push_back(mid);
        }
      }
      if (!kept.mids.empty())
      {
        answer.groups.push_back(std::move(kept));
      }
    }
    answer.extmapAllowMixed = ownOffer.extmapAllowMixed && reoffer.extmapAllowMixed;

    bool reofferShowsIce = false;
    for (std::size_t i = 0; i < lineCount && !reofferShowsIce; ++i)
    {
      if (results[i].rejected)
      {
        continue;
      }
      const auto& re = reoffer.mediaDescriptions[i];
      const bool hasUfrag = re.iceUfrag.has_value() || reoffer.iceUfrag.has_value();
      const bool hasPwd = re.icePwd.has_value() || reoffer.icePwd.has_value();
      reofferShowsIce = hasUfrag && hasPwd;
    }
    if (!reofferShowsIce)
    {
      answer.iceUfrag.reset();
      answer.icePwd.reset();
      answer.iceOptions.clear();
      answer.iceLite = false;
      for (std::size_t i = 0; i < lineCount; ++i)
      {
        if (results[i].rejected)
        {
          continue;
        }
        auto& out = answer.mediaDescriptions[i];
        out.candidates.clear();
        out.iceUfrag.reset();
        out.icePwd.reset();
        out.iceOptions.clear();
        out.endOfCandidates = false;
      }
    }

    // S8 (NR-8, RA-SC-6).
    const bool differs = answer != ownOffer;
    if (differs)
    {
      auto version = nextSessionVersion(ownOffer.origin->sessVersion);
      if (!version.has_value())
      {
        return std::nullopt;
      }
      answer.origin->sessVersion = std::move(*version);
    }
    return ReofferAnswer{std::move(answer), differs};
  }

  /// Flip an SDP direction for offer/answer per RFC 3264.
  static Direction flipDirection(Direction direction) noexcept
  {
    switch (direction)
    {
      case Direction::SENDRECV: return Direction::SENDRECV;
      case Direction::SENDONLY: return Direction::RECVONLY;
      case Direction::RECVONLY: return Direction::SENDONLY;
      case Direction::INACTIVE: return Direction::INACTIVE;
    }
    return Direction::SENDRECV;
  }

  /// Reverse an a=extmap direction qualifier for the answer (RFC 8285 §7:
  /// sendonly<->recvonly; sendrecv/inactive unchanged; absent stays absent ==
  /// sendrecv). Reuses flipDirection — no second direction reversal.
  static std::optional<Direction> flipExtmapDirection(std::optional<Direction> d) noexcept
  {
    if (!d.has_value())
    {
      return std::nullopt;
    }
    return flipDirection(*d);
  }

  /// Intersect two direction qualifiers as send/recv capability sets (absent ==
  /// sendrecv). Returns {keep, direction}: keep=false when the intersection is
  /// empty (no shared send or recv) — the caller drops the extension (RFC 8285
  /// §7). A full sendrecv result is reported as absent (nullopt) so the answer
  /// omits the redundant qualifier (RFC 8285 §5 default).
  static std::pair<bool, std::optional<Direction>>
  intersectDirections(std::optional<Direction> a, std::optional<Direction> b) noexcept
  {
    auto caps = [](std::optional<Direction> d) -> std::pair<bool, bool>
    {
      switch (d.value_or(Direction::SENDRECV))
      {
        case Direction::SENDRECV: return {true, true};
        case Direction::SENDONLY: return {true, false};
        case Direction::RECVONLY: return {false, true};
        case Direction::INACTIVE: return {false, false};
      }
      return {true, true};
    };
    const auto ca = caps(a);
    const auto cb = caps(b);
    const bool send = ca.first && cb.first;
    const bool recv = ca.second && cb.second;
    if (send && recv) { return {true, std::nullopt}; }
    if (send) { return {true, Direction::SENDONLY}; }
    if (recv) { return {true, Direction::RECVONLY}; }
    return {false, std::nullopt};
  }

  /// True when `media` advertises rtcp-fb (type, subtype) for payload type `pt`,
  /// counting a wildcard `a=rtcp-fb:* ...` entry as applying to every PT
  /// (RFC 4585 §5.1).
  static bool hasRtcpFb(const MediaDescription& media, std::uint8_t pt,
                        const std::string& type,
                        const std::optional<std::string>& subtype)
  {
    const std::string ptStr = std::to_string(pt);
    for (const auto& fb : media.rtcpFeedbacks)
    {
      if ((fb.payloadType == ptStr || fb.payloadType == "*")
          && fb.type == type && fb.subtype == subtype)
      {
        return true;
      }
    }
    return false;
  }

  /// True when `media` advertises rtcp-fb (type, subtype) as an explicit
  /// wildcard `*` entry (RFC 4585 §5.1).
  static bool hasRtcpFbWildcard(const MediaDescription& media,
                                const std::string& type,
                                const std::optional<std::string>& subtype)
  {
    for (const auto& fb : media.rtcpFeedbacks)
    {
      if (fb.payloadType == "*" && fb.type == type && fb.subtype == subtype)
      {
        return true;
      }
    }
    return false;
  }

  /// Build the answer's a=extmap set for one media section (RFC 8285 §7).
  /// Shared by the matched and mirror createAnswer branches. `offerStreamDir` is
  /// the offer m= section's effective direction: an extmap with NO direction
  /// qualifier inherits it (RFC 8285 §7), so it is resolved BEFORE the flip.
  /// The offer's numeric id is always reused (ids MUST NOT be remapped). When
  /// `answererMedia` is null (capability-blind fallback) every offered extension
  /// is kept, direction = flipped effective; otherwise the set is intersected by
  /// CASE-SENSITIVE URI (RFC 3986 — exact ==, never detail::iequals) and the
  /// direction is flip(offer) ∩ answerer, dropping an incompatible extension.
  /// A resolved direction equal to the answer's stream direction is emitted as
  /// absent (RFC 8285 §5 — the qualifier then inherits the stream direction).
  static std::vector<ExtMapAttribute>
  answerExtMaps(const MediaDescription& offerMedia, Direction offerStreamDir,
                const MediaDescription* answererMedia)
  {
    const Direction answerStreamDir = flipDirection(offerStreamDir);
    std::vector<ExtMapAttribute> result;
    for (const auto& oext : offerMedia.extMaps)
    {
      const Direction offerEff = oext.direction.value_or(offerStreamDir);
      const Direction flipped = flipDirection(offerEff);

      std::optional<Direction> outDir;
      if (answererMedia == nullptr)
      {
        outDir = flipped;
      }
      else
      {
        const ExtMapAttribute* aext = nullptr;
        for (const auto& ae : answererMedia->extMaps)
        {
          if (ae.uri == oext.uri)
          {
            aext = &ae;
            break;
          }
        }
        if (aext == nullptr)
        {
          continue;
        }
        const auto dir = intersectDirections(flipped, aext->direction);
        if (!dir.first)
        {
          continue;
        }
        outDir = dir.second; // nullopt == sendrecv
      }
      // Emit absent when it matches the stream direction the extmap would
      // otherwise inherit (keeps the wire minimal; RFC 8285 §5).
      if (outDir.has_value() && *outDir == answerStreamDir)
      {
        outDir = std::nullopt;
      }
      ExtMapAttribute out = oext;
      out.direction = outDir;
      result.push_back(std::move(out));
    }
    return result;
  }

  /// Set the direction attribute of a media section.
  static void setMediaDirection(MediaDescription& media, Direction direction) noexcept
  {
    media.direction = direction;
  }

  /// Disable a media section by setting port to 0 and direction to INACTIVE.
  static void disableMedia(MediaDescription& media) noexcept
  {
    media.port = 0;
    media.direction = Direction::INACTIVE;
  }

  /// Check if a media section is disabled (port == 0).
  static bool isMediaDisabled(const MediaDescription& media) noexcept
  {
    return media.port == 0;
  }

  /// Find a media section by its a=mid value. Returns nullptr if not found.
  static MediaDescription* findMediaByMid(SessionDescription& session,
                                           const std::string& mid) noexcept
  {
    for (auto& media : session.mediaDescriptions)
    {
      if (media.mid.has_value() && media.mid.value() == mid)
      {
        return &media;
      }
    }
    return nullptr;
  }

  /// Find a media section by its a=mid value (const overload).
  static const MediaDescription* findMediaByMid(const SessionDescription& session,
                                                  const std::string& mid) noexcept
  {
    for (const auto& media : session.mediaDescriptions)
    {
      if (media.mid.has_value() && media.mid.value() == mid)
      {
        return &media;
      }
    }
    return nullptr;
  }

  /// Generate random ICE credentials per RFC 8445 section 5.3.
  static std::pair<std::string, std::string> generateIceCredentials()
  {
    static constexpr char kChars[] =
        "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789+/";
    static constexpr std::size_t kCharCount = sizeof(kChars) - 1;

    std::random_device rd;
    std::mt19937 gen(rd());
    std::uniform_int_distribution<std::size_t> dist(0, kCharCount - 1);

    std::string ufrag(8, '\0');
    for (auto& c : ufrag)
    {
      c = kChars[dist(gen)];
    }

    std::string pwd(24, '\0');
    for (auto& c : pwd)
    {
      c = kChars[dist(gen)];
    }

    return {std::move(ufrag), std::move(pwd)};
  }

  /// Append a trickle ICE candidate to a media section.
  static void addIceCandidate(MediaDescription& media, const IceCandidate& candidate)
  {
    media.candidates.push_back(candidate);
  }

  /// Clear all ICE candidates from a media section.
  static void removeIceCandidates(MediaDescription& media) noexcept
  {
    media.candidates.clear();
    media.endOfCandidates = false;
  }

  /// Parse an m= format token to a payload type (0-127), non-throwing.
  /// Returns std::nullopt for non-numeric tokens (e.g. "webrtc-datachannel"),
  /// out-of-range values, or over-long digit strings. Uses std::from_chars so
  /// untrusted SDP can never throw std::out_of_range (unlike std::stoul).
  static std::optional<std::uint8_t> formatToPayloadType(const std::string& s) noexcept
  {
    // std::from_chars on an empty range returns errc::invalid_argument, which the
    // ec check below rejects — no separate empty guard needed.
    unsigned value = 0;
    const char* begin = s.data();
    const char* end = begin + s.size();
    auto res = std::from_chars(begin, end, value);
    if (res.ec != std::errc() || res.ptr != end || value > 127)
    {
      return std::nullopt;
    }
    return static_cast<std::uint8_t>(value);
  }

  /// The implied a=rtpmap for a payload type that arrived WITHOUT one, for the
  /// RFC 3551 static AUDIO assignments iora SIGNALS on the wire. RFC 4566 section
  /// 6 makes a=rtpmap optional for statically-assigned PTs; real endpoints (CUCM,
  /// older Avaya/Polycom, carrier SBCs) omit it. Membership in this set is a
  /// SYNTACTIC RFC 3551 / RFC 4566 question (what does this PT MEAN on the wire?)
  /// and is DISTINCT from decode capability (can iora_media render it?), which is
  /// enforced separately downstream via the iora_media registry
  /// (PayloadFormatRegistry::canResolve). The test is "does iora negotiate this
  /// static audio assignment?", NOT "does iora_media decode it?".
  ///   - CN (13) is IN the set: RFC 3389 Comfort Noise needs NO decoder to be
  ///     correctly echoed in an answer or classified on the receive path (the
  ///     receiver synthesizes noise locally), so its normalization is independent
  ///     of decode capability. See tracker 2026-07-27-1.
  ///   - G.729 (18) is OUT: a genuine decode-capability concern — synthesizing it
  ///     would advertise a codec we cannot render (inbound G.729 undecodable).
  ///     Keep excluded until a G.729 IPayloadFormat ships.
  /// channels is left unset so a synthesized entry is byte-identical to a parsed
  /// bare "PCMU/8000" / "CN/8000" (RFC 4566 section 6: an omitted channel count
  /// means one). The byte-identity is form-specific — an explicit "CN/8000/1"
  /// parses channels=1 — but matchCodecs compares only encodingName+clockRate, so
  /// the intersection still succeeds. G.722 (9) uses the RFC 3551 section 4.5.2
  /// 8000 RTP clock despite 16 kHz sampling. See tracker 2026-07-23-2 D4.
  /// Not noexcept: constructs a std::string encodingName (SSO-safe for these
  /// literals, but the return type owns heap storage in general).
  static std::optional<RtpMapAttribute> impliedStaticRtpMap(std::uint8_t pt)
  {
    switch (pt)
    {
      case 0: return RtpMapAttribute{0, "PCMU", 8000, std::nullopt};
      case 8: return RtpMapAttribute{8, "PCMA", 8000, std::nullopt};
      case 9: return RtpMapAttribute{9, "G722", 8000, std::nullopt};
      case 13: return RtpMapAttribute{13, "CN", 8000, std::nullopt};
      default: return std::nullopt;
    }
  }

  /// Return the media section's rtpMaps AUGMENTED with the implied rtpmap for
  /// each rtpmap-less RFC 3551 static PT listed on the m= line (never a
  /// formats-only projection that discards rtpMaps). Non-mutating: the caller's
  /// MediaDescription is untouched. Two-pass union (tracker 2026-07-23-2 C-1):
  ///  - PASS 1 walks media.formats IN ORDER so the m= fmt list drives preference
  ///    order; a listed PT contributes its existing rtpMap entry if present, else
  ///    a synthesized static entry, else (dynamic/unknown with no rtpmap) nothing.
  ///  - PASS 2 appends every rtpMaps entry whose PT the fmt list did not cover
  ///    (formats-less operands such as the createAnswer answerer or a
  ///    reconstructed local offer, and orphan rtpmaps) so no entry is ever
  ///    dropped and the legacy join-all-rtpMaps behavior is preserved.
  /// Duplicate-PT rtpmaps in a malformed SDP are deduped by first occurrence.
  static std::vector<RtpMapAttribute> normalizeStaticFormats(const MediaDescription& media)
  {
    std::vector<RtpMapAttribute> result;
    result.reserve(media.rtpMaps.size() + media.formats.size());
    std::vector<std::uint8_t> seen;

    // The RFC 3551 static assignments 0/8/9 are AUDIO. Only synthesize for an
    // audio m= line — a malformed video/application line listing 0/8/9 without
    // an a=rtpmap must not gain a phantom PCMU/PCMA/G722 entry. Existing rtpMaps
    // are still preserved for every media type (the union passes below).
    const bool synthesizeStatics = (media.mediaType == MediaType::AUDIO);

    auto isSeen = [&](std::uint8_t pt)
    {
      return std::find(seen.begin(), seen.end(), pt) != seen.end();
    };
    auto findRtpMap = [&](std::uint8_t pt) -> const RtpMapAttribute*
    {
      for (const auto& r : media.rtpMaps)
      {
        if (r.payloadType == pt)
        {
          return &r;
        }
      }
      return nullptr;
    };

    for (const auto& token : media.formats)
    {
      auto pt = formatToPayloadType(token);
      if (!pt.has_value() || isSeen(*pt))
      {
        continue;
      }
      if (const RtpMapAttribute* existing = findRtpMap(*pt))
      {
        result.push_back(*existing);
        seen.push_back(*pt);
      }
      else if (synthesizeStatics)
      {
        if (auto implied = impliedStaticRtpMap(*pt))
        {
          result.push_back(*implied);
          seen.push_back(*pt);
        }
      }
    }

    for (const auto& r : media.rtpMaps)
    {
      if (!isSeen(r.payloadType))
      {
        result.push_back(r);
        seen.push_back(r.payloadType);
      }
    }
    return result;
  }

  /// Intersect codec lists between offer and answer media sections.
  /// Returns codecs present in both, ordered by the answerer's preference.
  /// Both operands are first normalised (normalizeStaticFormats) so a
  /// conformant rtpmap-less static offer still negotiates (RFC 4566 section 6).
  static std::vector<RtpMapAttribute> matchCodecs(const MediaDescription& offer,
                                                    const MediaDescription& answer)
  {
    const std::vector<RtpMapAttribute> offerCodecs = normalizeStaticFormats(offer);
    const std::vector<RtpMapAttribute> answerCodecs = normalizeStaticFormats(answer);

    std::vector<RtpMapAttribute> result;
    for (const auto& answerCodec : answerCodecs)
    {
      for (const auto& offerCodec : offerCodecs)
      {
        if (detail::iequals(answerCodec.encodingName, offerCodec.encodingName)
            && answerCodec.clockRate == offerCodec.clockRate)
        {
          result.push_back(answerCodec);
          break;
        }
      }
    }
    return result;
  }

  /// Remove rtpmap, fmtp, and rtcp-fb entries for payload types not in the retain list.
  static void pruneUnusedCodecs(MediaDescription& media,
                                 const std::vector<std::uint8_t>& retainPayloadTypes)
  {
    auto isRetained = [&](std::uint8_t pt)
    {
      return std::find(retainPayloadTypes.begin(), retainPayloadTypes.end(), pt)
          != retainPayloadTypes.end();
    };

    // Non-throwing parse (formatToPayloadType uses std::from_chars): an
    // over-long all-digit fmt/rtcp-fb token from untrusted SDP can no longer
    // throw std::out_of_range out of pruneUnusedCodecs (tracker 2026-07-23-2
    // task 1.4).
    auto toPayloadType = [](const std::string& s) { return formatToPayloadType(s); };

    media.rtpMaps.erase(
      std::remove_if(media.rtpMaps.begin(), media.rtpMaps.end(),
        [&](const RtpMapAttribute& r) { return !isRetained(r.payloadType); }),
      media.rtpMaps.end());

    media.fmtps.erase(
      std::remove_if(media.fmtps.begin(), media.fmtps.end(),
        [&](const FmtpAttribute& f) { return !isRetained(f.payloadType); }),
      media.fmtps.end());

    media.rtcpFeedbacks.erase(
      std::remove_if(media.rtcpFeedbacks.begin(), media.rtcpFeedbacks.end(),
        [&](const RtcpFbAttribute& fb)
        {
          if (fb.payloadType == "*")
          {
            return false;
          }
          auto pt = toPayloadType(fb.payloadType);
          if (!pt.has_value())
          {
            return false;
          }
          return !isRetained(pt.value());
        }),
      media.rtcpFeedbacks.end());

    media.formats.erase(
      std::remove_if(media.formats.begin(), media.formats.end(),
        [&](const std::string& fmt)
        {
          auto pt = toPayloadType(fmt);
          if (!pt.has_value())
          {
            return false;
          }
          return !isRetained(pt.value());
        }),
      media.formats.end());
  }

  /// Create a MediaDescription with WebRTC defaults.
  static MediaDescription addTransceiver(MediaType type, const TransceiverOptions& options)
  {
    MediaDescription media;
    media.mediaType = type;
    media.port = 9;
    media.protocol = options.protocol;
    media.direction = options.direction;
    media.mid = options.mid;
    media.rtcpMux = true;
    media.setup = options.setup;

    if (options.iceUfrag.has_value())
    {
      media.iceUfrag = options.iceUfrag;
    }
    if (options.icePwd.has_value())
    {
      media.icePwd = options.icePwd;
    }
    if (options.fingerprint.has_value())
    {
      media.fingerprints.push_back(options.fingerprint.value());
    }
    if (options.msid.has_value())
    {
      media.msid.push_back(options.msid.value());
    }

    return media;
  }

  /// Create a MediaDescription for SCTP data channels per RFC 8841.
  static MediaDescription addDataChannel(const DataChannelOptions& options)
  {
    MediaDescription media;
    media.mediaType = MediaType::APPLICATION;
    media.port = 9;
    media.protocol = TransportProtocol::UDP_DTLS_SCTP;
    media.formats = {"webrtc-datachannel"};
    media.direction = Direction::SENDRECV;
    media.mid = options.mid;
    media.sctpPort = options.sctpPort;
    media.maxMessageSize = options.maxMessageSize;
    media.setup = options.setup;

    if (options.iceUfrag.has_value())
    {
      media.iceUfrag = options.iceUfrag;
    }
    if (options.icePwd.has_value())
    {
      media.icePwd = options.icePwd;
    }
    if (options.fingerprint.has_value())
    {
      media.fingerprints.push_back(options.fingerprint.value());
    }

    return media;
  }

  /// Scaffold a new SessionDescription for a WebRTC or SIP offer.
  ///
  /// The connection address is the caller's to supply: no c= is set at either
  /// level, so the result is incomplete per RFC 4566 §5.7 until the caller
  /// assigns one (see SessionDescription::effectiveConnection).
  ///
  /// Likewise the RTP media sections (audio/video) are scaffolded WITHOUT any
  /// formats/rtpMaps: the caller MUST populate each active RTP section's `formats`
  /// (and matching `a=rtpmap` for dynamic PTs) before serializing. The data-channel
  /// section is exempt — it is self-complete (`formats = {"webrtc-datachannel"}`).
  /// If an active RTP section is serialized with an empty formats list, the
  /// serializer renders it as a REJECTED stream (port 0) rather than advertising a
  /// placeholder codec (RFC 3264 §5.1/§8.2/§6) — a SILENT coercion, since
  /// serialize() gives no error signal. In particular, serializing an unpopulated
  /// createOffer() with `bundlePolicy = true` (the default) yields a NON-CONFORMANT
  /// BUNDLE offer (RFC 8843 §7.2.1: the suggested offerer-tagged m= section ends up
  /// zero-port). Contrast with
  /// createAnswer, whose contract differs: it ECHOES the offer's fmt list rather
  /// than requiring the caller to populate — but feeding it an unpopulated
  /// createOffer scaffold propagates the empty formats and is likewise rendered
  /// rejected.
  static SessionDescription createOffer(const OfferOptions& options = {})
  {
    SessionDescription session;
    session.version = 0;
    session.origin = freshOrigin();

    session.sessionName = "-";

    session.timeDescriptions.push_back({0, 0, {}});

    if (options.iceUfrag.has_value() && options.icePwd.has_value())
    {
      session.iceUfrag = options.iceUfrag;
      session.icePwd = options.icePwd;
    }
    else
    {
      auto creds = generateIceCredentials();
      session.iceUfrag = std::move(creds.first);
      session.icePwd = std::move(creds.second);
    }

    if (options.fingerprint.has_value())
    {
      session.fingerprints.push_back(options.fingerprint.value());
    }

    session.setup = options.dtlsSetup;
    session.iceOptions = {"trickle"};

    int midIndex = 0;

    if (options.audio)
    {
      MediaDescription audio;
      audio.mediaType = MediaType::AUDIO;
      audio.port = 9;
      audio.protocol = TransportProtocol::UDP_TLS_RTP_SAVPF;
      audio.direction = Direction::SENDRECV;
      audio.mid = std::to_string(midIndex++);
      audio.rtcpMux = options.rtcpMux;
      session.mediaDescriptions.push_back(std::move(audio));
    }

    if (options.video)
    {
      MediaDescription video;
      video.mediaType = MediaType::VIDEO;
      video.port = 9;
      video.protocol = TransportProtocol::UDP_TLS_RTP_SAVPF;
      video.direction = Direction::SENDRECV;
      video.mid = std::to_string(midIndex++);
      video.rtcpMux = options.rtcpMux;
      session.mediaDescriptions.push_back(std::move(video));
    }

    if (options.dataChannel)
    {
      DataChannelOptions dcOpts;
      dcOpts.mid = std::to_string(midIndex++);
      session.mediaDescriptions.push_back(addDataChannel(dcOpts));
    }

    if (options.bundlePolicy && !session.mediaDescriptions.empty())
    {
      GroupAttribute bundle;
      bundle.semantics = "BUNDLE";
      for (const auto& media : session.mediaDescriptions)
      {
        if (media.mid.has_value())
        {
          bundle.mids.push_back(media.mid.value());
        }
      }
      session.groups.push_back(std::move(bundle));
    }

    return session;
  }

  /// Generate an SDP answer from a received offer.
  ///
  /// As with createOffer, no c= is set at either level — the caller supplies
  /// the answer's connection address (RFC 4566 §5.7).
  ///
  /// MEDIA-WORTHINESS IS THE CONSUMER'S JOB, NOT THIS PRIMITIVE'S (tracker
  /// 2026-07-27-1, DD-createAnswer-no-non-media-guard). createAnswer is a faithful
  /// RFC 3264 §6 intersection: given an offer whose only format is a companion
  /// payload (RFC 3389 CN, RFC 4733 telephone-event, red) and an answerer that
  /// supports it, this emits a LIVE (non-port-0) answer stream carrying only that
  /// format. Deciding whether such a stream is worth a live port — a CN-only
  /// stream carries no speech — is a MEDIA-PLANE policy owned by the consumer
  /// (e.g. iora_media, which returns 488 / port-0 when hasAudioSendCodec() is
  /// false). This primitive deliberately does NOT classify media-worthiness, so it
  /// never duplicates the media registry's codec knowledge into the SDP layer.
  static SessionDescription createAnswer(const SessionDescription& offer,
                                          const AnswerOptions& answerOptions = {})
  {
    SessionDescription session;
    session.version = 0;
    session.origin = freshOrigin();

    session.sessionName = "-";

    session.timeDescriptions.push_back({0, 0, {}});

    if (answerOptions.iceUfrag.has_value() && answerOptions.icePwd.has_value())
    {
      session.iceUfrag = answerOptions.iceUfrag;
      session.icePwd = answerOptions.icePwd;
    }
    else
    {
      auto creds = generateIceCredentials();
      session.iceUfrag = std::move(creds.first);
      session.icePwd = std::move(creds.second);
    }

    if (answerOptions.fingerprint.has_value())
    {
      session.fingerprints.push_back(answerOptions.fingerprint.value());
    }

    session.setup = answerOptions.dtlsSetup;
    session.iceOptions = {"trickle"};

    // createAnswer is deliberately NON-BUNDLE-AWARE: it does NOT copy the offer's
    // a=group attributes into the answer. Echoing a=group:BUNDLE would name the
    // mids of sections this function rejects at port 0 (RFC 8843 §7.3.3(a) MUST
    // NOT), and echoing a=group:LS would assert lip-sync across a port-0/INACTIVE
    // rejected stream; more fundamentally this function implements none of RFC
    // 8843 §7.3's positive answerer obligations (no answerer-tagged section, no
    // a=bundle-only, every accepted section gets its own port), so advertising
    // any a=group would be a false claim. Per RFC 5888 §9.2 an answerer that does
    // not support a group's semantics returns an answer WITHOUT the group line
    // (mids are retained). A non-BUNDLE answer (no a=group, per-m= ports) is the
    // RFC 8843 §1.2 backward-compat baseline and is fully §7.3-conformant. A
    // BUNDLE/WebRTC consumer must NOT route BUNDLE offers through this generic
    // primitive (see tasks 2026-07-25-2 disposition C, 2026-09-02-5/6).


    // Indexed loop so the offer's effective (session-level-folded) direction can
    // be resolved per media via offer.effectiveDirection(i).
    for (std::size_t i = 0; i < offer.mediaDescriptions.size(); ++i)
    {
      const auto& offerMedia = offer.mediaDescriptions[i];
      MediaDescription answerMedia;

      // FAIL-SAFE: an offer whose <media> or <proto> token is unrecognized/
      // malformed (UNKNOWN) is rejected with port 0 BEFORE the declined/
      // APPLICATION/RTP dispatch — no arm may accept (port=9) a media type or
      // transport profile we cannot faithfully model. Placed pre-dispatch so it
      // covers the APPLICATION arm too (RFC 3264 §6/§8.2: reject an unsupported
      // stream with port 0). Echo the exact wire token so the rejected m= line
      // round-trips (never a "" toString).
      if (offerMedia.hasUnknownProfile())
      {
        session.mediaDescriptions.push_back(rejectedAnswerMedia(offerMedia));
        continue;
      }

      // FAIL-SAFE (2026-09-01-1 PART 2d): a RECOGNIZED but unmodelable MEDIA type
      // (T.38 fax, m=image) is likewise port-0-rejected before dispatch. Recognizing
      // IMAGE (types.hpp) removes it from the hasUnknownProfile() guard above, so
      // without this clause an m=image offer would fall through to the RTP else-arm
      // and be accepted at port 9 — a fax stream this SDP layer cannot answer. This
      // is a MEDIA-type reject ONLY: it inspects no <proto>, so createAnswer stays
      // transport-profile-agnostic and keeps answering DTLS-SRTP (UDP/TLS/RTP/SAVP[F])
      // with a fingerprint (that serviceability decision belongs to the media plane,
      // not this generic primitive).
      if (offerMedia.mediaType == MediaType::IMAGE)
      {
        session.mediaDescriptions.push_back(rejectedAnswerMedia(offerMedia));
        continue;
      }

      // A section is DECLINED when offered with port 0 (RFC 3264 §6/§8.2 — the
      // answer MUST also be port 0) or when its media type is locally rejected.
      // The port-0 test is first so it short-circuits the reject-list search.
      // A declined answer echoes the offer's media/proto and keeps >=1 format
      // token (RFC 4566 m= grammar), is marked INACTIVE, and dominates any
      // inherited session-level direction.
      const bool declined =
        isMediaDisabled(offerMedia)
        || std::find(answerOptions.rejectMediaTypes.begin(),
                     answerOptions.rejectMediaTypes.end(),
                     offerMedia.mediaType)
             != answerOptions.rejectMediaTypes.end();

      if (declined)
      {
        answerMedia = rejectedAnswerMedia(offerMedia);
      }
      else if (offerMedia.mediaType == MediaType::APPLICATION)
      {
        answerMedia.mediaType = MediaType::APPLICATION;
        answerMedia.port = 9;
        answerMedia.protocol = offerMedia.protocol;
        answerMedia.formats = offerMedia.formats;
        answerMedia.direction = Direction::SENDRECV;
        answerMedia.mid = offerMedia.mid;
        answerMedia.rtcpMux = offerMedia.rtcpMux;
        answerMedia.sctpPort = offerMedia.sctpPort;
        answerMedia.maxMessageSize = offerMedia.maxMessageSize;
      }
      else
      {
        answerMedia.mediaType = offerMedia.mediaType;
        answerMedia.port = 9;
        answerMedia.protocol = offerMedia.protocol;
        // Answer the offer's EFFECTIVE direction (session-level folded down per
        // RFC 4566 §5/§6), not the raw media-level field which is nullopt when
        // only a session-level direction was present. In-range index → Option B
        // guarantees a concrete value, so the deref is safe (RFC 3264 §6.1).
        answerMedia.direction = flipDirection(*offer.effectiveDirection(i));
        answerMedia.mid = offerMedia.mid;
        answerMedia.rtcpMux = offerMedia.rtcpMux;

        if (answerOptions.supportedMedia.has_value())
        {
          // Option A: the answerer declares its OWN capabilities. Emit the
          // answerer's rtpMaps / fmtps / rtcpFeedbacks (intersected with the
          // offer, keyed to the answerer PT) and the URI-intersected extMaps —
          // never a verbatim echo of the offerer's attributes (RFC 3264 §6;
          // RFC 7587 §7.1; RFC 4585 §4.2; RFC 8285 §7).
          const MediaDescription& answererMedia = answerOptions.supportedMedia.value();
          auto matched = matchCodecs(offerMedia, answererMedia);

          if (matched.empty())
          {
            answerMedia.port = 0;
            answerMedia.direction = Direction::INACTIVE;
            answerMedia.formats = offerMedia.formats;
          }
          else
          {
            // The offer's codecs normalized so rtpmap-less RFC 3551 statics also
            // resolve — used for the answerer-PT ↔ offer-PT correspondence.
            const std::vector<RtpMapAttribute> offerCodecs =
              normalizeStaticFormats(offerMedia);

            // Dedup guard shared by both rtcp-fb emit paths.
            auto pushUniqueFb = [&](RtcpFbAttribute e)
            {
              if (std::find(answerMedia.rtcpFeedbacks.begin(),
                            answerMedia.rtcpFeedbacks.end(), e)
                  == answerMedia.rtcpFeedbacks.end())
              {
                answerMedia.rtcpFeedbacks.push_back(std::move(e));
              }
            };

            answerMedia.rtpMaps = std::move(matched);
            for (const auto& codec : answerMedia.rtpMaps)
            {
              const std::uint8_t answererPt = codec.payloadType;
              const std::string answererPtStr = std::to_string(answererPt);
              answerMedia.formats.push_back(answererPtStr);

              // FMTP: the answerer's own fmtp for this PT (absent → codec
              // defaults; never the offerer's).
              for (const auto& fmtp : answererMedia.fmtps)
              {
                if (fmtp.payloadType == answererPt)
                {
                  answerMedia.fmtps.push_back(fmtp);
                }
              }

              // Offer PT for this codec: first name+clock match in offer m=
              // FMT-LIST order (deterministic tie-break; does not disambiguate
              // fmtp-differentiated same-name codecs — see tracker 2026-09-02-3).
              std::optional<std::uint8_t> offerPt;
              for (const auto& oc : offerCodecs)
              {
                if (detail::iequals(oc.encodingName, codec.encodingName)
                    && oc.clockRate == codec.clockRate)
                {
                  offerPt = oc.payloadType;
                  break;
                }
              }

              // RTCP-FB: intersection on the (type, subtype) tuple, keyed to the
              // answerer PT. An answerer specific-PT entry is kept when the offer
              // advertises the same feedback for the offer PT (specific or '*').
              // An answerer '*' entry is emitted verbatim only when the offer
              // also declares '*'; otherwise it is expanded to this PT when the
              // offer supports it (RFC 4585 §4.2 / §5.1).
              if (offerPt.has_value())
              {
                for (const auto& afb : answererMedia.rtcpFeedbacks)
                {
                  const bool specific = (afb.payloadType == answererPtStr);
                  const bool wildcard = (afb.payloadType == "*");
                  if (!specific && !wildcard)
                  {
                    continue;
                  }
                  if (!hasRtcpFb(offerMedia, *offerPt, afb.type, afb.subtype))
                  {
                    continue;
                  }
                  if (wildcard && hasRtcpFbWildcard(offerMedia, afb.type, afb.subtype))
                  {
                    // Both sides declare '*' — emit '*' once (section-scoped).
                    pushUniqueFb({"*", afb.type, afb.subtype});
                  }
                  else
                  {
                    // Emit / expand to this specific answerer PT.
                    pushUniqueFb({answererPtStr, afb.type, afb.subtype});
                  }
                }
              }
            }

            // A section-scoped '*' subsumes any specific-PT entry with the same
            // (type, subtype) — drop the redundant specifics (RFC 4585 §5.1).
            // Snapshot the wildcard tuples first so the remove_if predicate does
            // not read the vector it is compacting (order-independent).
            std::vector<std::pair<std::string, std::optional<std::string>>> wildFbs;
            for (const auto& fb : answerMedia.rtcpFeedbacks)
            {
              if (fb.payloadType == "*")
              {
                wildFbs.emplace_back(fb.type, fb.subtype);
              }
            }
            if (!wildFbs.empty())
            {
              answerMedia.rtcpFeedbacks.erase(
                std::remove_if(answerMedia.rtcpFeedbacks.begin(),
                               answerMedia.rtcpFeedbacks.end(),
                               [&](const RtcpFbAttribute& fb)
                               {
                                 return fb.payloadType != "*"
                                   && std::any_of(wildFbs.begin(), wildFbs.end(),
                                        [&](const auto& w)
                                        {
                                          return w.first == fb.type
                                            && w.second == fb.subtype;
                                        });
                               }),
                answerMedia.rtcpFeedbacks.end());
            }

            // PTIME / MAXPTIME: the answerer's own packetization preference
            // (RFC 3264 §6.1). Absent → omitted; never the offerer's.
            answerMedia.ptime = answererMedia.ptime;
            answerMedia.maxptime = answererMedia.maxptime;

            // EXTMAP (media-level): URI-intersected against the answerer, offer
            // id reused, direction reconciled (RFC 8285 §7 — see answerExtMaps).
            answerMedia.extMaps = answerExtMaps(
              offerMedia, *offer.effectiveDirection(i), &answererMedia);
          }
        }
        else
        {
          // Capability-blind fallback (no answerer template): accept the offer's
          // codecs as-offered and echo the offerer's fmtp / rtcp-fb. Echoing fmtp
          // is required for the RFC 4867 §8.3.1 MUST-echo framing params (AMR
          // octet-align et al.) and de-facto for H.264 packetization-mode; it
          // over-advertises the orthogonal opus/telephone-event params (RFC 7587
          // §7.1), and echoing rtcp-fb over-advertises feedback (RFC 4585 §4.2).
          // A correct capability-blind policy must be CODEC-AWARE (MUST-echo vs
          // MUST-NOT-echo) and is deferred to its own tracker (2026-09-02-4) — a
          // caller needing conformant per-codec negotiation supplies supportedMedia
          // and takes the matched branch above. Only the a=extmap direction flip
          // (RFC 8285 §7 — id reused) is applied here, a pure correctness fix.
          answerMedia.rtpMaps = offerMedia.rtpMaps;
          answerMedia.fmtps = offerMedia.fmtps;
          answerMedia.rtcpFeedbacks = offerMedia.rtcpFeedbacks;
          answerMedia.extMaps = answerExtMaps(
            offerMedia, *offer.effectiveDirection(i), nullptr);
          // Mirror the offer's m= fmt list directly (RFC 3264 section 6.1).
          // Building formats from rtpMaps would drop the offer's rtpmap-less
          // static PTs and emit an m= line with no format tokens — invalid SDP
          // per RFC 4566 section 5.14 (tracker 2026-07-23-2 task 1.3 / H-C).
          answerMedia.formats = offerMedia.formats;
        }
      }

      session.mediaDescriptions.push_back(std::move(answerMedia));
    }

    return session;
  }

  /// The answer media section that rejects one offered media section (RFC 3264 §6): port 0,
  /// direction inactive, the offer's media and proto (the raw tokens of an unknown one included),
  /// all its formats (copied as is; the serializer writes a placeholder when there are none) and
  /// its mid; nothing else.
  static MediaDescription rejectedAnswerMedia(const MediaDescription& offerMedia)
  {
    MediaDescription a;
    a.mediaType = offerMedia.mediaType;
    a.rawMediaType = offerMedia.rawMediaType;
    a.protocol = offerMedia.protocol;
    a.rawProtocol = offerMedia.rawProtocol;
    a.port = 0;
    a.formats = offerMedia.formats;
    a.direction = Direction::INACTIVE;
    a.mid = offerMedia.mid;
    return a;
  }

private:
  // An o= line is a line whose first two bytes are "o=" (no trimming).
  // equalIgnoringOriginLine and continueOrigin both use this test.
  static bool isOriginLine(std::string_view line)
  {
    return line.size() >= 2 && line[0] == 'o' && line[1] == '=';
  }

  // RA-SC-17: generic attributes whose answer is not ownOffer's value. At session
  // level: RFC 5939 capability negotiation (tcap, acap, pcfg) and RFC 4567
  // key-mgmt. At media level also BFCP floorctrl (RFC 8856). Names compare
  // exactly, as the parser stores them.
  static bool hasReofferBlockingAttribute(const std::vector<GenericAttribute>& attributes,
                                          bool mediaLevel)
  {
    for (const auto& attribute : attributes)
    {
      if (attribute.name == "tcap" || attribute.name == "acap" || attribute.name == "pcfg"
          || attribute.name == "key-mgmt" || (mediaLevel && attribute.name == "floorctrl"))
      {
        return true;
      }
    }
    return false;
  }

  // RA-SC-17 (i): a BFCP line (RFC 8856, RFC 8857): an UNKNOWN protocol whose
  // raw token ends in "/BFCP", compared without case.
  static bool isBfcpLine(const MediaDescription& media)
  {
    static constexpr std::string_view BFCP_SUFFIX = "/BFCP";
    if (media.protocol != TransportProtocol::UNKNOWN
        || media.rawProtocol.size() < BFCP_SUFFIX.size())
    {
      return false;
    }
    return detail::iequals(
      std::string_view(media.rawProtocol).substr(media.rawProtocol.size() - BFCP_SUFFIX.size()),
      BFCP_SUFFIX);
  }

  // NR-3 for one line (with RA-SC-1, RA-SC-10, RA-SC-15 (a) and RA-SC-20).
  // Writes the kept formats into `out` and records, in `chosenBy`, the re-offer
  // token that chose each kept own token. Returns false when no answer exists.
  static bool answerReofferFormats(const MediaDescription& own,
                                   const MediaDescription& re,
                                   MediaDescription& out,
                                   std::vector<std::pair<std::string, std::string>>& chosenBy)
  {
    // RA-SC-10: each distinct token once, at its first position (numeric tokens
    // by payload type number).
    auto distinctTokens = [](const std::vector<std::string>& formats)
    {
      std::vector<std::string> tokens;
      std::vector<std::uint8_t> numbers;
      for (const auto& token : formats)
      {
        const auto pt = formatToPayloadType(token);
        if (pt.has_value())
        {
          if (std::find(numbers.begin(), numbers.end(), *pt) != numbers.end())
          {
            continue;
          }
          numbers.push_back(*pt);
        }
        else if (std::find(tokens.begin(), tokens.end(), token) != tokens.end())
        {
          continue;
        }
        tokens.push_back(token);
      }
      return tokens;
    };

    const auto ownCodecs = normalizeStaticFormats(own);
    const auto reCodecs = normalizeStaticFormats(re);
    auto codecOf = [](const std::vector<RtpMapAttribute>& codecs,
                      const std::string& token) -> const RtpMapAttribute*
    {
      const auto pt = formatToPayloadType(token);
      if (!pt.has_value())
      {
        return nullptr;
      }
      for (const auto& codec : codecs)
      {
        if (codec.payloadType == *pt)
        {
          return &codec;
        }
      }
      return nullptr;
    };

    static constexpr std::uint8_t STATIC_RANGE_END = 35;
    const auto ownTokens = distinctTokens(own.formats);
    std::vector<std::string> chosenOwn;
    chosenBy.clear();

    for (const auto& reToken : distinctTokens(re.formats))
    {
      const RtpMapAttribute* reCodec = codecOf(reCodecs, reToken);
      const auto rePt = formatToPayloadType(reToken);
      std::vector<std::string> candidates;
      for (const auto& ownToken : ownTokens)
      {
        const RtpMapAttribute* ownCodec = codecOf(ownCodecs, ownToken);
        const auto ownPt = formatToPayloadType(ownToken);
        const bool samePt = rePt.has_value() && ownPt.has_value() && *rePt == *ownPt;
        bool match = false;
        if (reCodec != nullptr && ownCodec != nullptr)
        {
          match = (detail::iequals(reCodec->encodingName, ownCodec->encodingName)
                   && reCodec->clockRate == ownCodec->clockRate)
               || (samePt && *rePt < STATIC_RANGE_END);
        }
        else
        {
          match = reToken == ownToken || samePt;
        }
        if (match)
        {
          candidates.push_back(ownToken);
        }
      }

      if (candidates.empty())
      {
        continue;
      }
      std::string chosen;
      if (candidates.size() == 1)
      {
        chosen = candidates.front();
      }
      else
      {
        if (!rePt.has_value())
        {
          return false;
        }
        const auto match = std::find_if(candidates.begin(), candidates.end(),
            [&](const std::string& candidate)
            {
              const auto candidatePt = formatToPayloadType(candidate);
              return candidatePt.has_value() && *candidatePt == *rePt;
            });
        if (match == candidates.end())
        {
          return false;
        }
        chosen = *match;
      }
      if (std::find(chosenOwn.begin(), chosenOwn.end(), chosen) != chosenOwn.end())
      {
        return false;
      }
      chosenOwn.push_back(chosen);
      chosenBy.emplace_back(chosen, reToken);
    }

    std::vector<std::string> kept;
    for (const auto& ownToken : ownTokens)
    {
      if (std::find(chosenOwn.begin(), chosenOwn.end(), ownToken) != chosenOwn.end())
      {
        kept.push_back(ownToken);
      }
    }
    if (kept.empty())
    {
      return false;
    }
    if (kept != ownTokens)
    {
      out.formats = kept;
      std::vector<std::uint8_t> retained;
      for (const auto& token : kept)
      {
        const auto pt = formatToPayloadType(token);
        if (pt.has_value())
        {
          retained.push_back(*pt);
        }
      }
      pruneUnusedCodecs(out, retained);
    }
    return true;
  }

  // RA-SC-19: an own rtcp-fb entry of a kept format stays only where the
  // re-offer carries the same feedback for the format that chose it (RFC 4585
  // §4.2: the answer never adds feedback). A '*' entry stays only when every
  // kept numeric format has it. Other entries are left as they are.
  static void filterReofferRtcpFeedback(
      const MediaDescription& re,
      const std::vector<std::pair<std::string, std::string>>& chosenBy,
      MediaDescription& out)
  {
    std::vector<std::pair<std::uint8_t, std::uint8_t>> keptNumbers;
    for (const auto& [ownToken, reToken] : chosenBy)
    {
      const auto ownPt = formatToPayloadType(ownToken);
      const auto rePt = formatToPayloadType(reToken);
      if (ownPt.has_value() && rePt.has_value())
      {
        keptNumbers.emplace_back(*ownPt, *rePt);
      }
    }
    out.rtcpFeedbacks.erase(
      std::remove_if(out.rtcpFeedbacks.begin(), out.rtcpFeedbacks.end(),
        [&](const RtcpFbAttribute& feedback)
        {
          if (feedback.payloadType == "*")
          {
            for (const auto& kept : keptNumbers)
            {
              if (!hasRtcpFb(re, kept.second, feedback.type, feedback.subtype))
              {
                return true;
              }
            }
            return false;
          }
          const auto pt = formatToPayloadType(feedback.payloadType);
          if (!pt.has_value())
          {
            return false;
          }
          for (const auto& [ownPt, rePt] : keptNumbers)
          {
            if (ownPt == *pt)
            {
              return !hasRtcpFb(re, rePt, feedback.type, feedback.subtype);
            }
          }
          return false;
        }),
      out.rtcpFeedbacks.end());
  }
};

} // namespace sdp
} // namespace iora
