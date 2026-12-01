#include <catch2/catch.hpp>
#include <algorithm>
#include <regex>
#include <set>
#include <string>

#include "iora/sdp/offer_answer.hpp"
#include "iora/sdp/sdp_parser.hpp"
#include "iora/sdp/sdp_serializer.hpp"

using namespace iora::sdp;

// ---------------------------------------------------------------------------
// T8: Options default construction and equality
// ---------------------------------------------------------------------------

TEST_CASE("OfferOptions default construction and equality", "[offer_answer][options]")
{
  OfferOptions a;
  OfferOptions b;
  REQUIRE(a == b);
  REQUIRE(a.audio == true);
  REQUIRE(a.video == true);
  REQUIRE(a.dataChannel == false);
  REQUIRE_FALSE(a.iceUfrag.has_value());
  REQUIRE_FALSE(a.icePwd.has_value());
  REQUIRE_FALSE(a.fingerprint.has_value());
  REQUIRE(a.bundlePolicy == true);
  REQUIRE(a.rtcpMux == true);
  REQUIRE(a.dtlsSetup == SetupRole::ACTPASS);

  b.audio = false;
  REQUIRE(a != b);
}

TEST_CASE("AnswerOptions default construction and equality", "[offer_answer][options]")
{
  AnswerOptions a;
  AnswerOptions b;
  REQUIRE(a == b);
  REQUIRE_FALSE(a.iceUfrag.has_value());
  REQUIRE_FALSE(a.icePwd.has_value());
  REQUIRE_FALSE(a.fingerprint.has_value());
  REQUIRE(a.dtlsSetup == SetupRole::ACTIVE);
  REQUIRE_FALSE(a.supportedMedia.has_value());
  REQUIRE(a.rejectMediaTypes.empty());

  b.dtlsSetup = SetupRole::PASSIVE;
  REQUIRE(a != b);
}

TEST_CASE("TransceiverOptions default construction and equality", "[offer_answer][options]")
{
  TransceiverOptions a;
  TransceiverOptions b;
  REQUIRE(a == b);
  REQUIRE(a.mid.empty());
  REQUIRE(a.direction == Direction::SENDRECV);
  REQUIRE(a.protocol == TransportProtocol::UDP_TLS_RTP_SAVPF);
  REQUIRE_FALSE(a.iceUfrag.has_value());
  REQUIRE_FALSE(a.icePwd.has_value());
  REQUIRE_FALSE(a.fingerprint.has_value());
  REQUIRE(a.setup == SetupRole::ACTPASS);
  REQUIRE_FALSE(a.msid.has_value());

  b.mid = "1";
  REQUIRE(a != b);
}

TEST_CASE("DataChannelOptions default construction and equality", "[offer_answer][options]")
{
  DataChannelOptions a;
  DataChannelOptions b;
  REQUIRE(a == b);
  REQUIRE(a.mid.empty());
  REQUIRE(a.sctpPort == 5000);
  REQUIRE(a.maxMessageSize == 262144);
  REQUIRE_FALSE(a.iceUfrag.has_value());
  REQUIRE_FALSE(a.icePwd.has_value());
  REQUIRE_FALSE(a.fingerprint.has_value());
  REQUIRE(a.setup == SetupRole::ACTPASS);

  b.sctpPort = 9999;
  REQUIRE(a != b);
}

// ---------------------------------------------------------------------------
// T8: flipDirection
// ---------------------------------------------------------------------------

TEST_CASE("flipDirection", "[offer_answer][direction]")
{
  REQUIRE(OfferAnswer::flipDirection(Direction::SENDRECV) == Direction::SENDRECV);
  REQUIRE(OfferAnswer::flipDirection(Direction::SENDONLY) == Direction::RECVONLY);
  REQUIRE(OfferAnswer::flipDirection(Direction::RECVONLY) == Direction::SENDONLY);
  REQUIRE(OfferAnswer::flipDirection(Direction::INACTIVE) == Direction::INACTIVE);
}

// ---------------------------------------------------------------------------
// T8: setMediaDirection
// ---------------------------------------------------------------------------

TEST_CASE("setMediaDirection", "[offer_answer][direction]")
{
  MediaDescription media;
  media.direction = Direction::SENDRECV;
  OfferAnswer::setMediaDirection(media, Direction::RECVONLY);
  REQUIRE(media.direction == Direction::RECVONLY);
}

// ---------------------------------------------------------------------------
// T8: disableMedia
// ---------------------------------------------------------------------------

TEST_CASE("disableMedia", "[offer_answer][media]")
{
  SECTION("sets port=0 and direction=INACTIVE")
  {
    MediaDescription media;
    media.port = 9;
    media.direction = Direction::SENDRECV;
    OfferAnswer::disableMedia(media);
    REQUIRE(media.port == 0);
    REQUIRE(media.direction == Direction::INACTIVE);
  }

  SECTION("idempotent — calling on already-disabled media is safe")
  {
    MediaDescription media;
    media.port = 0;
    media.direction = Direction::INACTIVE;
    OfferAnswer::disableMedia(media);
    REQUIRE(media.port == 0);
    REQUIRE(media.direction == Direction::INACTIVE);
  }
}

// ---------------------------------------------------------------------------
// T8: isMediaDisabled
// ---------------------------------------------------------------------------

TEST_CASE("isMediaDisabled", "[offer_answer][media]")
{
  MediaDescription media;

  media.port = 0;
  REQUIRE(OfferAnswer::isMediaDisabled(media) == true);

  media.port = 9;
  REQUIRE(OfferAnswer::isMediaDisabled(media) == false);

  media.port = 5004;
  REQUIRE(OfferAnswer::isMediaDisabled(media) == false);
}

// ---------------------------------------------------------------------------
// T8: findMediaByMid
// ---------------------------------------------------------------------------

TEST_CASE("findMediaByMid", "[offer_answer][media]")
{
  SECTION("found case returns non-null pointer to correct section")
  {
    SessionDescription session;
    MediaDescription audio;
    audio.mid = "audio0";
    audio.mediaType = MediaType::AUDIO;
    session.mediaDescriptions.push_back(audio);

    auto* found = OfferAnswer::findMediaByMid(session, "audio0");
    REQUIRE(found != nullptr);
    REQUIRE(found->mediaType == MediaType::AUDIO);
    REQUIRE(found->mid.value() == "audio0");
  }

  SECTION("not found returns nullptr")
  {
    SessionDescription session;
    MediaDescription audio;
    audio.mid = "audio0";
    session.mediaDescriptions.push_back(audio);

    REQUIRE(OfferAnswer::findMediaByMid(session, "video0") == nullptr);
  }

  SECTION("const overload returns const pointer")
  {
    SessionDescription session;
    MediaDescription video;
    video.mid = "1";
    video.mediaType = MediaType::VIDEO;
    session.mediaDescriptions.push_back(video);

    const SessionDescription& constSession = session;
    const MediaDescription* found = OfferAnswer::findMediaByMid(constSession, "1");
    REQUIRE(found != nullptr);
    REQUIRE(found->mediaType == MediaType::VIDEO);
  }

  SECTION("multiple media sections, finds correct one")
  {
    SessionDescription session;
    MediaDescription m0;
    m0.mid = "0";
    m0.mediaType = MediaType::AUDIO;
    MediaDescription m1;
    m1.mid = "1";
    m1.mediaType = MediaType::VIDEO;
    MediaDescription m2;
    m2.mid = "2";
    m2.mediaType = MediaType::APPLICATION;
    session.mediaDescriptions = {m0, m1, m2};

    auto* found = OfferAnswer::findMediaByMid(session, "1");
    REQUIRE(found != nullptr);
    REQUIRE(found->mediaType == MediaType::VIDEO);

    found = OfferAnswer::findMediaByMid(session, "2");
    REQUIRE(found != nullptr);
    REQUIRE(found->mediaType == MediaType::APPLICATION);
  }

  SECTION("empty mediaDescriptions returns nullptr")
  {
    SessionDescription session;
    REQUIRE(OfferAnswer::findMediaByMid(session, "0") == nullptr);
  }

  SECTION("media section with mid == nullopt is skipped safely")
  {
    SessionDescription session;
    MediaDescription noMid;
    noMid.mediaType = MediaType::AUDIO;
    // mid is std::nullopt by default
    MediaDescription withMid;
    withMid.mid = "1";
    withMid.mediaType = MediaType::VIDEO;
    session.mediaDescriptions = {noMid, withMid};

    REQUIRE(OfferAnswer::findMediaByMid(session, "1") != nullptr);
    REQUIRE(OfferAnswer::findMediaByMid(session, "1")->mediaType == MediaType::VIDEO);
    REQUIRE(OfferAnswer::findMediaByMid(session, "0") == nullptr);
  }
}

// ---------------------------------------------------------------------------
// T8: generateIceCredentials
// ---------------------------------------------------------------------------

TEST_CASE("generateIceCredentials", "[offer_answer][ice]")
{
  SECTION("ufrag length >= 4 (implementation uses 8)")
  {
    auto [ufrag, pwd] = OfferAnswer::generateIceCredentials();
    REQUIRE(ufrag.size() >= 4);
    REQUIRE(ufrag.size() == 8);
  }

  SECTION("pwd length >= 22 (implementation uses 24)")
  {
    auto [ufrag, pwd] = OfferAnswer::generateIceCredentials();
    REQUIRE(pwd.size() >= 22);
    REQUIRE(pwd.size() == 24);
  }

  SECTION("characters are from [a-zA-Z0-9+/]")
  {
    std::regex validChars("^[a-zA-Z0-9+/]+$");
    auto [ufrag, pwd] = OfferAnswer::generateIceCredentials();
    REQUIRE(std::regex_match(ufrag, validChars));
    REQUIRE(std::regex_match(pwd, validChars));
  }

  SECTION("multiple calls produce different values")
  {
    std::set<std::string> ufrags;
    std::set<std::string> pwds;
    for (int i = 0; i < 5; ++i)
    {
      auto [u, p] = OfferAnswer::generateIceCredentials();
      ufrags.insert(u);
      pwds.insert(p);
    }
    REQUIRE(ufrags.size() > 1);
    REQUIRE(pwds.size() > 1);
  }
}

// ---------------------------------------------------------------------------
// T8: addIceCandidate
// ---------------------------------------------------------------------------

TEST_CASE("addIceCandidate", "[offer_answer][ice]")
{
  SECTION("candidate appended to vector")
  {
    MediaDescription media;
    IceCandidate cand;
    cand.foundation = "1";
    cand.component = 1;
    cand.address = "192.168.1.1";
    cand.port = 5000;
    OfferAnswer::addIceCandidate(media, cand);
    REQUIRE(media.candidates.size() == 1);
    REQUIRE(media.candidates[0].address == "192.168.1.1");
  }

  SECTION("multiple candidates accumulate")
  {
    MediaDescription media;
    IceCandidate c1;
    c1.foundation = "1";
    c1.address = "192.168.1.1";
    IceCandidate c2;
    c2.foundation = "2";
    c2.address = "10.0.0.1";
    OfferAnswer::addIceCandidate(media, c1);
    OfferAnswer::addIceCandidate(media, c2);
    REQUIRE(media.candidates.size() == 2);
    REQUIRE(media.candidates[0].address == "192.168.1.1");
    REQUIRE(media.candidates[1].address == "10.0.0.1");
  }
}

// ---------------------------------------------------------------------------
// T8: removeIceCandidates
// ---------------------------------------------------------------------------

TEST_CASE("removeIceCandidates", "[offer_answer][ice]")
{
  SECTION("candidates vector cleared and endOfCandidates set to false")
  {
    MediaDescription media;
    IceCandidate cand;
    cand.foundation = "1";
    media.candidates.push_back(cand);
    media.endOfCandidates = true;
    OfferAnswer::removeIceCandidates(media);
    REQUIRE(media.candidates.empty());
    REQUIRE(media.endOfCandidates == false);
  }

  SECTION("on already-empty candidates is a no-op")
  {
    MediaDescription media;
    media.endOfCandidates = false;
    OfferAnswer::removeIceCandidates(media);
    REQUIRE(media.candidates.empty());
    REQUIRE(media.endOfCandidates == false);
  }
}

// ---------------------------------------------------------------------------
// T9: matchCodecs
// ---------------------------------------------------------------------------

TEST_CASE("matchCodecs", "[offer_answer][codecs]")
{
  SECTION("basic intersection — offer has opus+PCMU, answer has PCMU+opus, result is PCMU then opus")
  {
    MediaDescription offer;
    offer.rtpMaps.push_back({111, "opus", 48000, std::uint8_t(2)});
    offer.rtpMaps.push_back({0, "PCMU", 8000, std::uint8_t(1)});

    MediaDescription answer;
    answer.rtpMaps.push_back({0, "PCMU", 8000, std::uint8_t(1)});
    answer.rtpMaps.push_back({96, "opus", 48000, std::uint8_t(2)});

    auto result = OfferAnswer::matchCodecs(offer, answer);
    REQUIRE(result.size() == 2);
    REQUIRE(result[0].encodingName == "PCMU");
    REQUIRE(result[0].payloadType == 0);
    REQUIRE(result[1].encodingName == "opus");
    REQUIRE(result[1].payloadType == 96);
  }

  SECTION("case-insensitive encoding name matching")
  {
    MediaDescription offer;
    offer.rtpMaps.push_back({111, "OPUS", 48000, std::uint8_t(2)});

    MediaDescription answer;
    answer.rtpMaps.push_back({96, "opus", 48000, std::uint8_t(2)});

    auto result = OfferAnswer::matchCodecs(offer, answer);
    REQUIRE(result.size() == 1);
    REQUIRE(result[0].encodingName == "opus");
    REQUIRE(result[0].payloadType == 96);
  }

  SECTION("clock rate must match — same name different rate produces no match")
  {
    MediaDescription offer;
    offer.rtpMaps.push_back({111, "opus", 48000, std::uint8_t(2)});

    MediaDescription answer;
    answer.rtpMaps.push_back({96, "opus", 16000, std::uint8_t(2)});

    auto result = OfferAnswer::matchCodecs(offer, answer);
    REQUIRE(result.empty());
  }

  SECTION("no overlap returns empty vector")
  {
    MediaDescription offer;
    offer.rtpMaps.push_back({111, "opus", 48000, std::uint8_t(2)});

    MediaDescription answer;
    answer.rtpMaps.push_back({96, "VP8", 90000, {}});

    auto result = OfferAnswer::matchCodecs(offer, answer);
    REQUIRE(result.empty());
  }

  SECTION("answerer's payload type numbers used in result")
  {
    MediaDescription offer;
    offer.rtpMaps.push_back({111, "opus", 48000, std::uint8_t(2)});

    MediaDescription answer;
    answer.rtpMaps.push_back({120, "opus", 48000, std::uint8_t(2)});

    auto result = OfferAnswer::matchCodecs(offer, answer);
    REQUIRE(result.size() == 1);
    REQUIRE(result[0].payloadType == 120);
  }

  SECTION("video codecs work correctly")
  {
    MediaDescription offer;
    offer.rtpMaps.push_back({96, "VP8", 90000, {}});
    offer.rtpMaps.push_back({97, "H264", 90000, {}});

    MediaDescription answer;
    answer.rtpMaps.push_back({100, "H264", 90000, {}});
    answer.rtpMaps.push_back({101, "VP8", 90000, {}});

    auto result = OfferAnswer::matchCodecs(offer, answer);
    REQUIRE(result.size() == 2);
    REQUIRE(result[0].encodingName == "H264");
    REQUIRE(result[0].payloadType == 100);
    REQUIRE(result[1].encodingName == "VP8");
    REQUIRE(result[1].payloadType == 101);
  }

  SECTION("empty rtpMaps in offer returns empty vector")
  {
    MediaDescription offer;
    MediaDescription answer;
    answer.rtpMaps.push_back({96, "opus", 48000, std::uint8_t(2)});

    auto result = OfferAnswer::matchCodecs(offer, answer);
    REQUIRE(result.empty());
  }

  SECTION("empty rtpMaps in answer returns empty vector")
  {
    MediaDescription offer;
    offer.rtpMaps.push_back({111, "opus", 48000, std::uint8_t(2)});
    MediaDescription answer;

    auto result = OfferAnswer::matchCodecs(offer, answer);
    REQUIRE(result.empty());
  }
}

// ---------------------------------------------------------------------------
// T9b: static-PT normalisation (rtpmap-less RFC 3551 static payload types)
//      tracker 2026-07-23-2 — matchCodecs must consult the m= fmt list.
// ---------------------------------------------------------------------------

TEST_CASE("matchCodecs joins rtpmap-less static PTs (discriminator)",
          "[offer_answer][codecs][static-pt]")
{
  // DISCRIMINATOR (tracker task 3.1): a conformant G.711 offer that lists its
  // static PTs on the m= line WITHOUT any a=rtpmap must still negotiate. Fails
  // TODAY because matchCodecs reads only rtpMaps and ignores formats.
  MediaDescription offer;
  offer.mediaType = MediaType::AUDIO; // static-PT synthesis is audio-only
  offer.formats = {"0", "8"}; // m=audio ... RTP/AVP 0 8, no a=rtpmap lines
  // offer.rtpMaps intentionally empty

  MediaDescription answer;
  answer.rtpMaps.push_back({0, "PCMU", 8000, {}});

  auto result = OfferAnswer::matchCodecs(offer, answer);
  REQUIRE(result.size() == 1);
  REQUIRE(result[0].encodingName == "PCMU");
  REQUIRE(result[0].payloadType == 0);
}

TEST_CASE("normalizeStaticFormats and matchCodecs — static PT scenarios",
          "[offer_answer][codecs][static-pt]")
{
  SECTION("3.2 mixed styles: rtpmap-less offer PT 0 vs explicit a=rtpmap answer joins")
  {
    MediaDescription offer;
    offer.mediaType = MediaType::AUDIO;
    offer.formats = {"0"};
    MediaDescription answer;
    answer.rtpMaps.push_back({0, "PCMU", 8000, {}});

    auto result = OfferAnswer::matchCodecs(offer, answer);
    REQUIRE(result.size() == 1);
    REQUIRE(result[0].encodingName == "PCMU");
    REQUIRE(result[0].payloadType == 0);
  }

  SECTION("3.3 dynamic PT 96 with no rtpmap does NOT join")
  {
    MediaDescription offer;
    offer.formats = {"96"}; // dynamic, no a=rtpmap — meaningless per RFC 4566 §6
    MediaDescription answer;
    answer.rtpMaps.push_back({96, "opus", 48000, std::uint8_t(2)});

    auto result = OfferAnswer::matchCodecs(offer, answer);
    REQUIRE(result.empty());
  }

  SECTION("3.4 CN (PT 13) rtpmap-less IS synthesized as CN/8000 and joins (tracker 2026-07-27-1)")
  {
    // RFC 3551 Table 4: PT 13 = CN/8000. RFC 4566 §6: a=rtpmap is OPTIONAL for a
    // static PT, so a bare '13' is conformant (dominant CUCM / carrier-SBC wire
    // form). AUDIO-gated: mediaType MUST be AUDIO for synthesis (the
    // `synthesizeStatics` gate in normalizeStaticFormats). NOTE this section
    // formerly asserted the OPPOSITE ("NOT synthesized")
    // and passed VACUOUSLY only because its fixture left mediaType=UNKNOWN, gating
    // synthesis off regardless of the switch — inverted per cpp17 step-0 H-1.
    MediaDescription offer;
    offer.mediaType = MediaType::AUDIO;
    offer.formats = {"13"};

    auto norm = OfferAnswer::normalizeStaticFormats(offer);
    REQUIRE(norm.size() == 1);
    REQUIRE(norm[0].payloadType == 13);
    REQUIRE(norm[0].encodingName == "CN");
    REQUIRE(norm[0].clockRate == 8000);
    REQUIRE_FALSE(norm[0].channels.has_value()); // byte-identical to bare CN/8000

    // Both sides carry bare CN -> matchCodecs retains it.
    MediaDescription answer;
    answer.mediaType = MediaType::AUDIO;
    answer.formats = {"13"};
    auto result = OfferAnswer::matchCodecs(offer, answer);
    REQUIRE(result.size() == 1);
    REQUIRE(result[0].encodingName == "CN");
    REQUIRE(result[0].payloadType == 13);
  }

  SECTION("3.5 G.722 (PT 9) synthesizes with the RFC 3551 §4.5.2 8000 RTP clock")
  {
    MediaDescription offer;
    offer.mediaType = MediaType::AUDIO;
    offer.formats = {"9"};
    auto norm = OfferAnswer::normalizeStaticFormats(offer);
    REQUIRE(norm.size() == 1);
    REQUIRE(norm[0].encodingName == "G722");
    REQUIRE(norm[0].clockRate == 8000); // NOT 16000
    REQUIRE_FALSE(norm[0].channels.has_value());
  }

  SECTION("3.6 NEGATIVE: G.729 (PT 18) rtpmap-less is NOT synthesized / does NOT join (no decoder, RFC 3264 §6.1)")
  {
    // mediaType=AUDIO so this GENUINELY exercises impliedStaticRtpMap's
    // `default: return nullopt` (18 has no case) — NOT the audio gate. It must
    // FAIL if someone adds `case 18`. iora renders no G.729; never advertise it.
    // (Formerly left mediaType=UNKNOWN and passed vacuously — cpp17 step-0 H-2.)
    MediaDescription offer;
    offer.mediaType = MediaType::AUDIO;
    offer.formats = {"18"};
    auto norm = OfferAnswer::normalizeStaticFormats(offer);
    REQUIRE(norm.empty());

    MediaDescription answer;
    answer.mediaType = MediaType::AUDIO;
    answer.rtpMaps.push_back({18, "G729", 8000, {}});
    auto result = OfferAnswer::matchCodecs(offer, answer);
    REQUIRE(result.empty());
  }

  SECTION("3.6b CN cross-operand: bare-13 offer vs explicit a=rtpmap:13 answer intersects (tracker 4c)")
  {
    // matchCodecs normalizes each operand INDEPENDENTLY: the offer's bare 13
    // synthesizes CN, the answer's explicit a=rtpmap:13 is used as-is, and the
    // intersection returns the ANSWERER's entry (matchCodecs pushes answerCodec) —
    // there is NO synthesized-vs-explicit reconciliation ACROSS operands (not a dedup).
    MediaDescription offer;
    offer.mediaType = MediaType::AUDIO;
    offer.formats = {"13"}; // bare -> synthesized
    MediaDescription answer;
    answer.mediaType = MediaType::AUDIO;
    answer.rtpMaps.push_back({13, "CN", 8000, {}}); // explicit
    auto result = OfferAnswer::matchCodecs(offer, answer);
    REQUIRE(result.size() == 1);
    REQUIRE(result[0].encodingName == "CN");
    REQUIRE(result[0].payloadType == 13);
  }

  SECTION("3.6c CN within-section: explicit a=rtpmap:13 wins over synthesized via PASS1 (tracker 4e)")
  {
    // ONE section listing 13 in formats AND carrying an explicit a=rtpmap:13
    // CN/8000/1: PASS1 findRtpMap short-circuits before the synthesis branch, so
    // exactly the EXPLICIT entry (channels=1) survives — no duplicate synthesized
    // nullopt entry is appended.
    MediaDescription media;
    media.mediaType = MediaType::AUDIO;
    media.formats = {"13"};
    media.rtpMaps.push_back({13, "CN", 8000, std::uint8_t(1)});
    auto norm = OfferAnswer::normalizeStaticFormats(media);
    REQUIRE(norm.size() == 1);
    REQUIRE(norm[0].payloadType == 13);
    REQUIRE(norm[0].encodingName == "CN");
    REQUIRE(norm[0].channels.has_value());
    REQUIRE(norm[0].channels.value() == 1);
  }

  SECTION("3.6d CN coexists with a dynamic audio codec: opus/111 + bare 13 both normalize (tracker 4f)")
  {
    // A real dynamic-PT codec (explicit a=rtpmap:111 opus/48000) plus a bare static
    // CN/13: normalizeStaticFormats yields BOTH; matchCodecs (answerer has both)
    // retains BOTH. The recv-clock-follows-the-decodable-codec assertion lives in
    // the iora_media co-land test (tracker 2026-07-27-1 item 6), not here.
    MediaDescription offer;
    offer.mediaType = MediaType::AUDIO;
    offer.formats = {"111", "13"};
    offer.rtpMaps.push_back({111, "opus", 48000, std::uint8_t(2)});
    auto norm = OfferAnswer::normalizeStaticFormats(offer);
    REQUIRE(norm.size() == 2);
    bool hasOpus = false, hasCn = false;
    for (const auto& r : norm)
    {
      hasOpus |= (r.encodingName == "opus" && r.clockRate == 48000);
      hasCn |= (r.encodingName == "CN" && r.clockRate == 8000);
    }
    REQUIRE(hasOpus);
    REQUIRE(hasCn);

    MediaDescription answer;
    answer.mediaType = MediaType::AUDIO;
    answer.formats = {"111", "13"};
    answer.rtpMaps.push_back({111, "opus", 48000, std::uint8_t(2)});
    auto result = OfferAnswer::matchCodecs(offer, answer);
    REQUIRE(result.size() == 2);
  }

  SECTION("3.9 non-mutation: matchCodecs and normalizeStaticFormats leave the input unchanged")
  {
    MediaDescription offer;
    offer.formats = {"0", "8"};
    MediaDescription answer;
    answer.rtpMaps.push_back({0, "PCMU", 8000, {}});

    const MediaDescription offerBefore = offer;
    const MediaDescription answerBefore = answer;
    (void)OfferAnswer::matchCodecs(offer, answer);
    REQUIRE(offer.formats == offerBefore.formats);
    REQUIRE(offer.rtpMaps == offerBefore.rtpMaps);
    REQUIRE(answer.formats == answerBefore.formats);
    REQUIRE(answer.rtpMaps == answerBefore.rtpMaps);

    // normalizeStaticFormats itself must not mutate its const& input.
    (void)OfferAnswer::normalizeStaticFormats(offer);
    REQUIRE(offer.formats == offerBefore.formats);
    REQUIRE(offer.rtpMaps == offerBefore.rtpMaps);
  }

  SECTION("L-1 both operands rtpmap-less static -> both synthesize and join")
  {
    MediaDescription offer;
    offer.mediaType = MediaType::AUDIO;
    offer.formats = {"0", "8"};
    MediaDescription answer;
    answer.mediaType = MediaType::AUDIO;
    answer.formats = {"0", "8"};

    auto result = OfferAnswer::matchCodecs(offer, answer);
    REQUIRE(result.size() == 2);
    bool hasPcmu = false, hasPcma = false;
    for (const auto& c : result)
    {
      hasPcmu |= (c.encodingName == "PCMU");
      hasPcma |= (c.encodingName == "PCMA");
    }
    REQUIRE(hasPcmu);
    REQUIRE(hasPcma);
  }

  SECTION("L-4 non-audio media does NOT synthesize static audio PTs")
  {
    MediaDescription video;
    video.mediaType = MediaType::VIDEO;
    video.formats = {"0", "8", "9"}; // malformed: audio static PTs on a video m= line
    auto norm = OfferAnswer::normalizeStaticFormats(video);
    REQUIRE(norm.empty()); // no phantom PCMU/PCMA/G722 for a video section
  }

  SECTION("3.10 dedup: PT listed in formats AND present in rtpMaps yields one entry")
  {
    MediaDescription offer;
    offer.formats = {"0"};
    offer.rtpMaps.push_back({0, "PCMU", 8000, {}});

    auto norm = OfferAnswer::normalizeStaticFormats(offer);
    REQUIRE(norm.size() == 1);
    REQUIRE(norm[0].payloadType == 0);
    REQUIRE(norm[0].encodingName == "PCMU");
  }

  SECTION("3.11 preference order: fmt-list order drives the answerer result order")
  {
    // Answer (the outer/preference operand) offers PCMU(0, static-no-rtpmap)
    // first, opus(96, rtpmap) second on its m= line.
    MediaDescription answer;
    answer.mediaType = MediaType::AUDIO;
    answer.formats = {"0", "96"};
    answer.rtpMaps.push_back({96, "opus", 48000, std::uint8_t(2)});

    MediaDescription offer; // a peer that supports both
    offer.mediaType = MediaType::AUDIO;
    offer.rtpMaps.push_back({0, "PCMU", 8000, {}});
    offer.rtpMaps.push_back({111, "opus", 48000, std::uint8_t(2)});

    auto result = OfferAnswer::matchCodecs(offer, answer);
    REQUIRE(result.size() == 2);
    REQUIRE(result[0].encodingName == "PCMU"); // fmt-list preferred, not opus
    REQUIRE(result[1].encodingName == "opus");
  }

  SECTION("3.12 static + dynamic mix: both negotiate")
  {
    MediaDescription offer;
    offer.mediaType = MediaType::AUDIO;
    offer.formats = {"0", "96"}; // PT 0 static-no-rtpmap, PT 96 dynamic-with-rtpmap
    offer.rtpMaps.push_back({96, "opus", 48000, std::uint8_t(2)});

    MediaDescription answer;
    answer.rtpMaps.push_back({0, "PCMU", 8000, {}});
    answer.rtpMaps.push_back({96, "opus", 48000, std::uint8_t(2)});

    auto result = OfferAnswer::matchCodecs(offer, answer);
    REQUIRE(result.size() == 2);
    bool hasPcmu = false, hasOpus = false;
    for (const auto& c : result)
    {
      hasPcmu |= (c.encodingName == "PCMU");
      hasOpus |= (c.encodingName == "opus");
    }
    REQUIRE(hasPcmu);
    REQUIRE(hasOpus);
  }

  SECTION("3.13 untrusted input: non-numeric / over-long / out-of-range tokens ignored, no throw")
  {
    MediaDescription offer;
    offer.mediaType = MediaType::AUDIO;
    offer.formats = {"webrtc-datachannel", "99999999999999999999", "200", "0"};
    std::vector<RtpMapAttribute> norm;
    REQUIRE_NOTHROW(norm = OfferAnswer::normalizeStaticFormats(offer));
    // Only the valid static PT 0 survives.
    REQUIRE(norm.size() == 1);
    REQUIRE(norm[0].payloadType == 0);
    REQUIRE(norm[0].encodingName == "PCMU");
  }

  SECTION("3.15 CUCM/DTMF: rtpmap-less static audio + explicit telephone-event")
  {
    MediaDescription offer;
    offer.mediaType = MediaType::AUDIO;
    offer.formats = {"0", "101"}; // PCMU (no rtpmap) + telephone-event (rtpmap)
    offer.rtpMaps.push_back({101, "telephone-event", 8000, {}});

    MediaDescription answer;
    answer.rtpMaps.push_back({0, "PCMU", 8000, {}});
    answer.rtpMaps.push_back({101, "telephone-event", 8000, {}});

    auto result = OfferAnswer::matchCodecs(offer, answer);
    REQUIRE(result.size() == 2);
    bool hasPcmu = false, hasTev = false;
    for (const auto& c : result)
    {
      hasPcmu |= (c.encodingName == "PCMU");
      hasTev |= detail::iequals(c.encodingName, "telephone-event");
    }
    REQUIRE(hasPcmu);
    REQUIRE(hasTev);
  }

  SECTION("3.18 C-1 guard: rtpMaps populated + formats empty returns the full rtpMaps set")
  {
    // Models the createAnswer answerer operand (rtpMaps = supportedMedia.rtpMaps, no
    // formats) and iora_media's synthLocalOffer. PASS 2 must recover every entry.
    MediaDescription media;
    media.rtpMaps.push_back({0, "PCMU", 8000, {}});
    media.rtpMaps.push_back({8, "PCMA", 8000, {}});
    media.rtpMaps.push_back({111, "opus", 48000, std::uint8_t(2)});
    REQUIRE(media.formats.empty());

    auto norm = OfferAnswer::normalizeStaticFormats(media);
    REQUIRE(norm.size() == 3);
    REQUIRE(norm[0].payloadType == 0);
    REQUIRE(norm[1].payloadType == 8);
    REQUIRE(norm[2].payloadType == 111);
  }
}

TEST_CASE("createAnswer — rtpmap-less static offer produces a conformant answer",
          "[offer_answer][codecs][static-pt]")
{
  auto makeStaticOffer = [](std::vector<std::string> fmts)
  {
    SessionDescription offer;
    MediaDescription m;
    m.mediaType = MediaType::AUDIO;
    m.port = 5004;
    m.protocol = TransportProtocol::RTP_AVP;
    m.direction = Direction::SENDRECV;
    m.formats = std::move(fmts);
    offer.mediaDescriptions.push_back(std::move(m));
    return offer;
  };

  // Option-A answerer capabilities (mediaType=AUDIO invariant named once); the
  // meaningful rtpMap list stays at each call site.
  auto answererCaps = [](std::vector<RtpMapAttribute> maps)
  {
    AnswerOptions opts;
    opts.supportedMedia = MediaDescription{};
    opts.supportedMedia->mediaType = MediaType::AUDIO;
    opts.supportedMedia->rtpMaps = std::move(maps);
    return opts;
  };

  SECTION("3.7 supportedMedia branch: answers a real port + explicit rtpmap, not port 0/INACTIVE")
  {
    SessionDescription offer = makeStaticOffer({"0", "8"});
    AnswerOptions opts;
    opts.supportedMedia = MediaDescription{};
    opts.supportedMedia->rtpMaps = std::vector<RtpMapAttribute>{{0, "PCMU", 8000, {}}};

    SessionDescription answer = OfferAnswer::createAnswer(offer, opts);
    REQUIRE(answer.mediaDescriptions.size() == 1);
    const auto& am = answer.mediaDescriptions[0];
    REQUIRE(am.port != 0);
    REQUIRE(am.direction != Direction::INACTIVE);
    REQUIRE(am.rtpMaps.size() == 1);
    REQUIRE(am.rtpMaps[0].encodingName == "PCMU"); // explicit a=rtpmap in the answer
    REQUIRE(am.rtpMaps[0].payloadType == 0);
    bool hasFmt0 = std::find(am.formats.begin(), am.formats.end(), "0") != am.formats.end();
    REQUIRE(hasFmt0);
  }

  SECTION("3.8 no-supportedMedia mirror: answer echoes the offer's non-empty fmt list")
  {
    SessionDescription offer = makeStaticOffer({"0", "8"});
    SessionDescription answer = OfferAnswer::createAnswer(offer); // no supportedMedia

    REQUIRE(answer.mediaDescriptions.size() == 1);
    const auto& am = answer.mediaDescriptions[0];
    REQUIRE_FALSE(am.formats.empty()); // NOT an invalid empty-format m= line
    REQUIRE(am.formats == offer.mediaDescriptions[0].formats);
  }

  SECTION("3.8b no-supportedMedia mirror, NORMAL offer: precise formats + rtpMaps contract")
  {
    SessionDescription offer;
    MediaDescription m;
    m.mediaType = MediaType::AUDIO;
    m.port = 5004;
    m.protocol = TransportProtocol::RTP_AVP;
    m.direction = Direction::SENDRECV;
    m.formats = {"0", "96"};
    m.rtpMaps.push_back({0, "PCMU", 8000, {}});
    m.rtpMaps.push_back({96, "opus", 48000, std::uint8_t(2)});
    offer.mediaDescriptions.push_back(m);

    SessionDescription answer = OfferAnswer::createAnswer(offer);
    REQUIRE(answer.mediaDescriptions.size() == 1);
    const auto& am = answer.mediaDescriptions[0];
    REQUIRE(am.formats == offer.mediaDescriptions[0].formats); // fmt-list order
    REQUIRE(am.rtpMaps == offer.mediaDescriptions[0].rtpMaps);
  }

  SECTION("3.9 non-mutation: createAnswer supportedMedia path leaves the offer unchanged")
  {
    SessionDescription offer = makeStaticOffer({"0", "8"});
    const SessionDescription offerBefore = offer;
    AnswerOptions opts;
    opts.supportedMedia = MediaDescription{};
    opts.supportedMedia->rtpMaps = std::vector<RtpMapAttribute>{{0, "PCMU", 8000, {}}};
    (void)OfferAnswer::createAnswer(offer, opts);
    REQUIRE(offer == offerBefore); // SessionDescription operator== deep-compares
  }

  // "some rtpMap has encodingName CN" — reused by the presence/absence sections.
  auto answerHasCn = [](const SessionDescription& a)
  {
    const auto& maps = a.mediaDescriptions[0].rtpMaps;
    return std::any_of(maps.begin(), maps.end(),
                       [](const RtpMapAttribute& r) { return r.encodingName == "CN"; });
  };

  SECTION("M-1 createAnswer emits CN at PT 13 alongside a real codec (answer_shape c2, tracker 2026-07-27-1)")
  {
    // Bare-static offer PCMU + CN (the dominant CUCM / carrier-SBC wire form).
    // The answerer supports both and declares CN at the RFC 3551 static PT 13; the
    // answer MUST retain CN. If this fails, the remedy is to supply the answerer's
    // CN capability — NEVER to weaken the assertion.
    SessionDescription offer = makeStaticOffer({"0", "13"});
    AnswerOptions opts = answererCaps({{0, "PCMU", 8000, {}}, {13, "CN", 8000, {}}});

    SessionDescription answer = OfferAnswer::createAnswer(offer, opts);
    REQUIRE(answer.mediaDescriptions.size() == 1);
    const auto& am = answer.mediaDescriptions[0];
    REQUIRE(am.port != 0);
    REQUIRE(am.direction != Direction::INACTIVE);
    REQUIRE(std::any_of(am.rtpMaps.begin(), am.rtpMaps.end(),
      [](const RtpMapAttribute& r)
      { return r.payloadType == 13 && r.encodingName == "CN" && r.clockRate == 8000; }));
    // CN must NOT be advertised as the primary codec — PCMU precedes CN in the
    // answerer-preference-ordered fmt list (RFC 3264 §6). (sip step-4 LOW-1)
    auto idx0 = std::find(am.formats.begin(), am.formats.end(), "0");
    auto idx13 = std::find(am.formats.begin(), am.formats.end(), "13");
    REQUIRE(idx0 != am.formats.end());
    REQUIRE(idx13 != am.formats.end());
    REQUIRE(idx0 < idx13);
    // Serialized form carries the EXACT bare a=rtpmap:13 CN/8000 line (no /N suffix,
    // CRLF-terminated — pins channels-absence on the wire). (sip step-4 LOW-2)
    const std::string text = SdpSerializer::serialize(answer);
    REQUIRE(text.find("a=rtpmap:13 CN/8000\r\n") != std::string::npos);
  }

  SECTION("M-2 createAnswer port-0/INACTIVE for a CN-only offer when the answerer lacks CN (RFC 3264 §6)")
  {
    // No common MEDIA codec (answerer has PCMU, offer is CN-only): iora_sdp
    // rejects the stream with port 0 / INACTIVE, preserving the m= section — it
    // NEVER 488s the session (a SIP-layer decision).
    SessionDescription offer = makeStaticOffer({"13"});
    AnswerOptions opts = answererCaps({{0, "PCMU", 8000, {}}});
    SessionDescription answer = OfferAnswer::createAnswer(offer, opts);
    REQUIRE(answer.mediaDescriptions.size() == 1);
    const auto& am = answer.mediaDescriptions[0];
    REQUIRE(am.port == 0);
    REQUIRE(am.direction == Direction::INACTIVE);
  }

  SECTION("createAnswer is a faithful RFC 3264 §6 primitive: CN-only offer + CN answerer -> LIVE CN-only answer (DD-createAnswer-no-non-media-guard)")
  {
    // Pins the HUMAN-SIGNED design decision (tracker 2026-07-27-1): createAnswer
    // does NOT filter for media-worthiness. A CN-only offer against a CN-capable
    // answerer yields a LIVE (non-port-0) answer carrying only CN. Media-worthiness
    // (a CN-only stream carries no speech) is the CONSUMER's policy (iora_media
    // 488s / port-0s it), NOT this SDP primitive's. Do NOT "fix" this into a
    // non-media port-0 guard here — that would push media-plane codec knowledge
    // into the wrong layer.
    SessionDescription offer = makeStaticOffer({"13"});
    AnswerOptions opts = answererCaps({{13, "CN", 8000, {}}});
    SessionDescription answer = OfferAnswer::createAnswer(offer, opts);
    REQUIRE(answer.mediaDescriptions.size() == 1);
    const auto& am = answer.mediaDescriptions[0];
    REQUIRE(am.port != 0);
    REQUIRE(am.direction != Direction::INACTIVE);
    REQUIRE(am.rtpMaps.size() == 1);
    REQUIRE(am.rtpMaps[0].encodingName == "CN");
    REQUIRE(am.rtpMaps[0].payloadType == 13);
  }

  SECTION("createAnswer is stateless across re-offers: CN present then dropped (RFC 3264 §8, tracker 4g)")
  {
    AnswerOptions opts = answererCaps({{0, "PCMU", 8000, {}}, {13, "CN", 8000, {}}});

    SessionDescription a1 = OfferAnswer::createAnswer(makeStaticOffer({"0", "13"}), opts);
    REQUIRE(answerHasCn(a1));

    // CN dropped in the re-offer -> answer has no CN (per-offer stateless).
    SessionDescription a2 = OfferAnswer::createAnswer(makeStaticOffer({"0"}), opts);
    REQUIRE_FALSE(answerHasCn(a2));
  }

  SECTION("createAnswer under hold: CN survives a sendonly offer with flipped direction (RFC 3264 §8.4, tracker 4h)")
  {
    SessionDescription offer = makeStaticOffer({"0", "13"});
    offer.mediaDescriptions[0].direction = Direction::SENDONLY;
    AnswerOptions opts = answererCaps({{0, "PCMU", 8000, {}}, {13, "CN", 8000, {}}});
    SessionDescription answer = OfferAnswer::createAnswer(offer, opts);
    REQUIRE(answer.mediaDescriptions[0].direction == Direction::RECVONLY); // flipped
    REQUIRE(answerHasCn(answer));
  }

  SECTION("createAnswer: bare 13 -> CN does not collide with telephone-event (RFC 4733, tracker 4i)")
  {
    // A bare '13' resolves to CN (static) while an explicit a=rtpmap:101
    // telephone-event/8000 coexists; the two must NOT be conflated. Guards against
    // a future edit adding a spurious static telephone-event mapping.
    SessionDescription offer = makeStaticOffer({"13", "101"});
    offer.mediaDescriptions[0].rtpMaps.push_back({101, "telephone-event", 8000, {}});
    AnswerOptions opts = answererCaps({{13, "CN", 8000, {}}, {101, "telephone-event", 8000, {}}});
    SessionDescription answer = OfferAnswer::createAnswer(offer, opts);
    const auto& am = answer.mediaDescriptions[0];
    // EXACTLY the two intersected codecs — no phantom synthesized static entry.
    REQUIRE(am.rtpMaps.size() == 2);
    bool hasCn = false, hasTev = false;
    for (const auto& r : am.rtpMaps)
    {
      if (r.payloadType == 13)
      {
        hasCn |= (r.encodingName == "CN");
      }
      if (r.payloadType == 101)
      {
        hasTev |= detail::iequals(r.encodingName, "telephone-event");
      }
    }
    REQUIRE(hasCn);
    REQUIRE(hasTev);
  }
}

TEST_CASE("matchCodecs joins rtpmap-less static PTs parsed from SDP TEXT",
          "[offer_answer][codecs][static-pt]")
{
  // 3.14 end-to-end: exercises parseMediaLine -> formats -> normalizeStaticFormats,
  // which the direct-construct tests cannot catch (a wiring regression would be
  // invisible to them).
  const std::string sdp =
      "v=0\r\n"
      "o=- 1 1 IN IP4 127.0.0.1\r\n"
      "s=-\r\n"
      "c=IN IP4 127.0.0.1\r\n"
      "t=0 0\r\n"
      "m=audio 5004 RTP/AVP 0 8\r\n"; // static PTs, NO a=rtpmap

  auto parsed = SdpParser::parse(sdp);
  REQUIRE(parsed.hasValue());
  REQUIRE(parsed.value->mediaDescriptions.size() == 1);
  const MediaDescription& offer = parsed.value->mediaDescriptions[0];
  REQUIRE(offer.rtpMaps.empty());       // no a=rtpmap parsed
  REQUIRE(offer.formats == std::vector<std::string>{"0", "8"});

  MediaDescription answer;
  answer.rtpMaps.push_back({0, "PCMU", 8000, {}});

  auto result = OfferAnswer::matchCodecs(offer, answer);
  REQUIRE(result.size() == 1);
  REQUIRE(result[0].encodingName == "PCMU");
}

// ---------------------------------------------------------------------------
// T9: pruneUnusedCodecs
// ---------------------------------------------------------------------------

TEST_CASE("pruneUnusedCodecs", "[offer_answer][codecs]")
{
  SECTION("removes rtpmap, fmtp, rtcp-fb for non-retained PTs")
  {
    MediaDescription media;
    media.rtpMaps.push_back({111, "opus", 48000, std::uint8_t(2)});
    media.rtpMaps.push_back({0, "PCMU", 8000, std::uint8_t(1)});
    media.fmtps.push_back({111, "minptime=10;useinbandfec=1", {}});
    media.fmtps.push_back({0, "mode=20", {}});
    media.rtcpFeedbacks.push_back({"111", "transport-cc", {}});
    media.rtcpFeedbacks.push_back({"0", "nack", {}});
    media.formats = {"111", "0"};

    OfferAnswer::pruneUnusedCodecs(media, {111});

    REQUIRE(media.rtpMaps.size() == 1);
    REQUIRE(media.rtpMaps[0].payloadType == 111);
    REQUIRE(media.fmtps.size() == 1);
    REQUIRE(media.fmtps[0].payloadType == 111);
    REQUIRE(media.rtcpFeedbacks.size() == 1);
    REQUIRE(media.rtcpFeedbacks[0].payloadType == "111");
    REQUIRE(media.formats.size() == 1);
    REQUIRE(media.formats[0] == "111");
  }

  SECTION("retains wildcard rtcp-fb ('*')")
  {
    MediaDescription media;
    media.rtpMaps.push_back({111, "opus", 48000, std::uint8_t(2)});
    media.rtpMaps.push_back({0, "PCMU", 8000, std::uint8_t(1)});
    media.rtcpFeedbacks.push_back({"*", "transport-cc", {}});
    media.rtcpFeedbacks.push_back({"0", "nack", {}});
    media.formats = {"111", "0"};

    OfferAnswer::pruneUnusedCodecs(media, {111});

    REQUIRE(media.rtcpFeedbacks.size() == 1);
    REQUIRE(media.rtcpFeedbacks[0].payloadType == "*");
  }

  SECTION("non-numeric formats preserved")
  {
    MediaDescription media;
    media.rtpMaps.push_back({111, "opus", 48000, std::uint8_t(2)});
    media.formats = {"111", "webrtc-datachannel"};

    OfferAnswer::pruneUnusedCodecs(media, {});

    REQUIRE(media.rtpMaps.empty());
    REQUIRE(media.formats.size() == 1);
    REQUIRE(media.formats[0] == "webrtc-datachannel");
  }

  SECTION("empty retain list removes all codec attributes but preserves non-numeric formats")
  {
    MediaDescription media;
    media.rtpMaps.push_back({111, "opus", 48000, std::uint8_t(2)});
    media.rtpMaps.push_back({96, "VP8", 90000, {}});
    media.fmtps.push_back({111, "minptime=10", {}});
    media.rtcpFeedbacks.push_back({"111", "transport-cc", {}});
    media.rtcpFeedbacks.push_back({"*", "nack", {}});
    media.formats = {"111", "96", "webrtc-datachannel"};

    OfferAnswer::pruneUnusedCodecs(media, {});

    REQUIRE(media.rtpMaps.empty());
    REQUIRE(media.fmtps.empty());
    REQUIRE(media.rtcpFeedbacks.size() == 1);
    REQUIRE(media.rtcpFeedbacks[0].payloadType == "*");
    REQUIRE(media.formats.size() == 1);
    REQUIRE(media.formats[0] == "webrtc-datachannel");
  }

  SECTION("on media with no codec attributes is a no-op")
  {
    MediaDescription media;
    media.mediaType = MediaType::APPLICATION;
    media.formats = {"webrtc-datachannel"};
    media.sctpPort = 5000;

    OfferAnswer::pruneUnusedCodecs(media, {111});

    REQUIRE(media.formats.size() == 1);
    REQUIRE(media.formats[0] == "webrtc-datachannel");
    REQUIRE(media.rtpMaps.empty());
    REQUIRE(media.fmtps.empty());
    REQUIRE(media.rtcpFeedbacks.empty());
  }
}

// ---------------------------------------------------------------------------
// T9: addTransceiver
// ---------------------------------------------------------------------------

TEST_CASE("addTransceiver", "[offer_answer][factory]")
{
  SECTION("audio with defaults")
  {
    TransceiverOptions opts;
    opts.mid = "0";
    auto media = OfferAnswer::addTransceiver(MediaType::AUDIO, opts);

    REQUIRE(media.mediaType == MediaType::AUDIO);
    REQUIRE(media.port == 9);
    REQUIRE(media.protocol == TransportProtocol::UDP_TLS_RTP_SAVPF);
    REQUIRE(media.direction == Direction::SENDRECV);
    REQUIRE(media.mid.has_value());
    REQUIRE(media.mid.value() == "0");
    REQUIRE(media.rtcpMux == true);
    REQUIRE(media.setup.has_value());
    REQUIRE(media.setup.value() == SetupRole::ACTPASS);
    // Optional fields should be absent when not provided
    REQUIRE_FALSE(media.iceUfrag.has_value());
    REQUIRE_FALSE(media.icePwd.has_value());
    REQUIRE(media.fingerprints.empty());
    REQUIRE(media.msid.empty());
  }

  SECTION("video with custom options")
  {
    TransceiverOptions opts;
    opts.mid = "1";
    opts.direction = Direction::RECVONLY;
    opts.iceUfrag = "testufrag";
    opts.icePwd = "testpwd123456789012345";
    opts.fingerprint = FingerprintAttribute{"sha-256", "AA:BB:CC"};
    opts.setup = SetupRole::ACTIVE;
    opts.msid = MsidAttribute{"stream0", "track0"};

    auto media = OfferAnswer::addTransceiver(MediaType::VIDEO, opts);

    REQUIRE(media.mediaType == MediaType::VIDEO);
    REQUIRE(media.direction == Direction::RECVONLY);
    REQUIRE(media.mid.value() == "1");
    REQUIRE(media.iceUfrag.has_value());
    REQUIRE(media.iceUfrag.value() == "testufrag");
    REQUIRE(media.icePwd.has_value());
    REQUIRE(media.icePwd.value() == "testpwd123456789012345");
    REQUIRE(media.fingerprints.size() == 1);
    REQUIRE(media.fingerprints[0].hashFunction == "sha-256");
    REQUIRE(media.fingerprints[0].fingerprint == "AA:BB:CC");
    REQUIRE(media.setup.value() == SetupRole::ACTIVE);
    REQUIRE(media.msid.size() == 1);
    REQUIRE(media.msid[0].streamId == "stream0");
    REQUIRE(media.msid[0].trackId.value() == "track0");
  }

  SECTION("msid from options pushed into msid vector (single element)")
  {
    TransceiverOptions opts;
    opts.mid = "a";
    opts.msid = MsidAttribute{"mystream", std::nullopt};

    auto media = OfferAnswer::addTransceiver(MediaType::AUDIO, opts);
    REQUIRE(media.msid.size() == 1);
    REQUIRE(media.msid[0].streamId == "mystream");
    REQUIRE_FALSE(media.msid[0].trackId.has_value());
  }

  SECTION("formats vector is empty (application adds codecs)")
  {
    TransceiverOptions opts;
    opts.mid = "0";
    auto media = OfferAnswer::addTransceiver(MediaType::AUDIO, opts);
    REQUIRE(media.formats.empty());
  }
}

// ---------------------------------------------------------------------------
// T9: addDataChannel
// ---------------------------------------------------------------------------

TEST_CASE("addDataChannel", "[offer_answer][factory]")
{
  SECTION("default options")
  {
    DataChannelOptions opts;
    opts.mid = "2";
    auto media = OfferAnswer::addDataChannel(opts);

    REQUIRE(media.mediaType == MediaType::APPLICATION);
    REQUIRE(media.port == 9);
    REQUIRE(media.protocol == TransportProtocol::UDP_DTLS_SCTP);
    REQUIRE(media.formats.size() == 1);
    REQUIRE(media.formats[0] == "webrtc-datachannel");
    REQUIRE(media.direction == Direction::SENDRECV);
    REQUIRE(media.mid.has_value());
    REQUIRE(media.mid.value() == "2");
    REQUIRE(media.sctpPort.has_value());
    REQUIRE(media.sctpPort.value() == 5000);
    REQUIRE(media.maxMessageSize.has_value());
    REQUIRE(media.maxMessageSize.value() == 262144);
    REQUIRE(media.setup.has_value());
    REQUIRE(media.setup.value() == SetupRole::ACTPASS);
    // Optional fields should be absent when not provided
    REQUIRE_FALSE(media.iceUfrag.has_value());
    REQUIRE_FALSE(media.icePwd.has_value());
    REQUIRE(media.fingerprints.empty());
  }

  SECTION("custom options")
  {
    DataChannelOptions opts;
    opts.mid = "dc0";
    opts.sctpPort = 9999;
    opts.maxMessageSize = 65536;
    opts.iceUfrag = "dcufrag";
    opts.icePwd = "dcpwd12345678901234567";
    opts.fingerprint = FingerprintAttribute{"sha-1", "11:22:33"};
    opts.setup = SetupRole::PASSIVE;

    auto media = OfferAnswer::addDataChannel(opts);

    REQUIRE(media.sctpPort.value() == 9999);
    REQUIRE(media.maxMessageSize.value() == 65536);
    REQUIRE(media.iceUfrag.value() == "dcufrag");
    REQUIRE(media.icePwd.value() == "dcpwd12345678901234567");
    REQUIRE(media.fingerprints.size() == 1);
    REQUIRE(media.fingerprints[0].hashFunction == "sha-1");
    REQUIRE(media.setup.value() == SetupRole::PASSIVE);
  }
}

// ---------------------------------------------------------------------------
// T9: createOffer
// ---------------------------------------------------------------------------

TEST_CASE("createOffer", "[offer_answer][offer]")
{
  SECTION("default options — audio+video, no data channel")
  {
    auto offer = OfferAnswer::createOffer();
    REQUIRE(offer.mediaDescriptions.size() == 2);
    REQUIRE(offer.mediaDescriptions[0].mediaType == MediaType::AUDIO);
    REQUIRE(offer.mediaDescriptions[1].mediaType == MediaType::VIDEO);
  }

  SECTION("verify v=0")
  {
    auto offer = OfferAnswer::createOffer();
    REQUIRE(offer.version == 0);
  }

  SECTION("origin with random sessId, sessVersion='1', username='-', address='0.0.0.0'")
  {
    auto offer = OfferAnswer::createOffer();
    REQUIRE_FALSE(offer.origin->sessId.empty());
    REQUIRE(offer.origin->sessVersion == "1");
    REQUIRE(offer.origin->username == "-");
    REQUIRE(offer.origin->netType == NetworkType::IN);
    REQUIRE(offer.origin->addrType == AddressType::IP4);
    REQUIRE(offer.origin->address == "0.0.0.0");
    REQUIRE(offer.sessionName == "-");
  }

  SECTION("timeDescriptions has one entry with startTime=0, stopTime=0")
  {
    auto offer = OfferAnswer::createOffer();
    REQUIRE(offer.timeDescriptions.size() == 1);
    REQUIRE(offer.timeDescriptions[0].startTime == 0);
    REQUIRE(offer.timeDescriptions[0].stopTime == 0);
    REQUIRE(offer.timeDescriptions[0].repeatTimes.empty());
  }

  SECTION("ICE credentials at session level (auto-generated)")
  {
    auto offer = OfferAnswer::createOffer();
    REQUIRE(offer.iceUfrag.has_value());
    REQUIRE(offer.icePwd.has_value());
    REQUIRE(offer.iceUfrag.value().size() >= 4);
    REQUIRE(offer.icePwd.value().size() >= 22);
  }

  SECTION("ICE credentials use provided values when given")
  {
    OfferOptions opts;
    opts.iceUfrag = "myufrag1";
    opts.icePwd = "mypwd123456789012345678";

    auto offer = OfferAnswer::createOffer(opts);
    REQUIRE(offer.iceUfrag.value() == "myufrag1");
    REQUIRE(offer.icePwd.value() == "mypwd123456789012345678");
  }

  SECTION("fingerprint at session level when provided")
  {
    OfferOptions opts;
    opts.fingerprint = FingerprintAttribute{"sha-256", "AA:BB:CC:DD"};

    auto offer = OfferAnswer::createOffer(opts);
    REQUIRE(offer.fingerprints.size() == 1);
    REQUIRE(offer.fingerprints[0].hashFunction == "sha-256");
    REQUIRE(offer.fingerprints[0].fingerprint == "AA:BB:CC:DD");
  }

  SECTION("no fingerprint when not provided")
  {
    auto offer = OfferAnswer::createOffer();
    REQUIRE(offer.fingerprints.empty());
  }

  SECTION("BUNDLE group with correct mids when bundlePolicy=true")
  {
    auto offer = OfferAnswer::createOffer();
    REQUIRE(offer.groups.size() == 1);
    REQUIRE(offer.groups[0].semantics == "BUNDLE");
    REQUIRE(offer.groups[0].mids.size() == 2);
    REQUIRE(offer.groups[0].mids[0] == "0");
    REQUIRE(offer.groups[0].mids[1] == "1");
  }

  SECTION("no BUNDLE group when bundlePolicy=false")
  {
    OfferOptions opts;
    opts.bundlePolicy = false;
    auto offer = OfferAnswer::createOffer(opts);
    REQUIRE(offer.groups.empty());
  }

  SECTION("rtcpMux=true on media sections")
  {
    auto offer = OfferAnswer::createOffer();
    for (const auto& m : offer.mediaDescriptions)
    {
      REQUIRE(m.rtcpMux == true);
    }
  }

  SECTION("rtcpMux=false on media sections")
  {
    OfferOptions opts;
    opts.rtcpMux = false;
    auto offer = OfferAnswer::createOffer(opts);
    REQUIRE(offer.mediaDescriptions[0].rtcpMux == false);
    REQUIRE(offer.mediaDescriptions[1].rtcpMux == false);
  }

  SECTION("audio=false, video=true — only video section")
  {
    OfferOptions opts;
    opts.audio = false;
    opts.video = true;
    auto offer = OfferAnswer::createOffer(opts);
    REQUIRE(offer.mediaDescriptions.size() == 1);
    REQUIRE(offer.mediaDescriptions[0].mediaType == MediaType::VIDEO);
    REQUIRE(offer.mediaDescriptions[0].mid.value() == "0");
  }

  SECTION("audio=true, video=false — only audio section")
  {
    OfferOptions opts;
    opts.audio = true;
    opts.video = false;
    auto offer = OfferAnswer::createOffer(opts);
    REQUIRE(offer.mediaDescriptions.size() == 1);
    REQUIRE(offer.mediaDescriptions[0].mediaType == MediaType::AUDIO);
    REQUIRE(offer.mediaDescriptions[0].mid.value() == "0");
  }

  SECTION("dataChannel=true — application section added")
  {
    OfferOptions opts;
    opts.audio = false;
    opts.video = false;
    opts.dataChannel = true;
    auto offer = OfferAnswer::createOffer(opts);
    REQUIRE(offer.mediaDescriptions.size() == 1);
    REQUIRE(offer.mediaDescriptions[0].mediaType == MediaType::APPLICATION);
    REQUIRE(offer.mediaDescriptions[0].sctpPort.has_value());
    REQUIRE(offer.mediaDescriptions[0].sctpPort.value() == 5000);
    REQUIRE(offer.mediaDescriptions[0].maxMessageSize.has_value());
    REQUIRE(offer.mediaDescriptions[0].maxMessageSize.value() == 262144);
  }

  SECTION("audio+video+dataChannel — three sections with mids '0','1','2'")
  {
    OfferOptions opts;
    opts.dataChannel = true;
    auto offer = OfferAnswer::createOffer(opts);
    REQUIRE(offer.mediaDescriptions.size() == 3);
    REQUIRE(offer.mediaDescriptions[0].mid.value() == "0");
    REQUIRE(offer.mediaDescriptions[0].mediaType == MediaType::AUDIO);
    REQUIRE(offer.mediaDescriptions[1].mid.value() == "1");
    REQUIRE(offer.mediaDescriptions[1].mediaType == MediaType::VIDEO);
    REQUIRE(offer.mediaDescriptions[2].mid.value() == "2");
    REQUIRE(offer.mediaDescriptions[2].mediaType == MediaType::APPLICATION);

    REQUIRE(offer.groups.size() == 1);
    REQUIRE(offer.groups[0].mids.size() == 3);
    REQUIRE(offer.groups[0].mids[2] == "2");
  }

  SECTION("audio=false, video=false, dataChannel=false — no media sections")
  {
    OfferOptions opts;
    opts.audio = false;
    opts.video = false;
    opts.dataChannel = false;
    auto offer = OfferAnswer::createOffer(opts);
    REQUIRE(offer.mediaDescriptions.empty());
    REQUIRE(offer.groups.empty());
  }

  SECTION("setup = options.dtlsSetup")
  {
    OfferOptions opts;
    opts.dtlsSetup = SetupRole::PASSIVE;
    auto offer = OfferAnswer::createOffer(opts);
    REQUIRE(offer.setup.has_value());
    REQUIRE(offer.setup.value() == SetupRole::PASSIVE);
  }

  SECTION("iceOptions = {'trickle'}")
  {
    auto offer = OfferAnswer::createOffer();
    REQUIRE(offer.iceOptions.size() == 1);
    REQUIRE(offer.iceOptions[0] == "trickle");
  }

  SECTION("serializes to valid SDP (parse succeeds with no errors)")
  {
    OfferOptions opts;
    opts.iceUfrag = "testufrag";
    opts.icePwd = "testpwd123456789012345678";
    auto offer = OfferAnswer::createOffer(opts);

    // Add codecs so m= lines have formats
    offer.mediaDescriptions[0].rtpMaps.push_back({111, "opus", 48000, std::uint8_t(2)});
    offer.mediaDescriptions[0].formats.push_back("111");
    offer.mediaDescriptions[1].rtpMaps.push_back({96, "VP8", 90000, {}});
    offer.mediaDescriptions[1].formats.push_back("96");

    auto sdp = SdpSerializer::serialize(offer);
    auto result = SdpParser::parse(sdp);
    REQUIRE_FALSE(result.error.has_value());
    REQUIRE(result.value.has_value());
  }
}

// ---------------------------------------------------------------------------
// T9: createAnswer
// ---------------------------------------------------------------------------

TEST_CASE("createAnswer", "[offer_answer][answer]")
{
  // Build a basic offer for most tests
  auto makeOffer = []()
  {
    OfferOptions opts;
    opts.iceUfrag = "offerufrag";
    opts.icePwd = "offerpwd12345678901234";
    auto offer = OfferAnswer::createOffer(opts);

    // Add codecs
    offer.mediaDescriptions[0].rtpMaps.push_back({111, "opus", 48000, std::uint8_t(2)});
    offer.mediaDescriptions[0].rtpMaps.push_back({0, "PCMU", 8000, std::uint8_t(1)});
    offer.mediaDescriptions[0].formats = {"111", "0"};

    offer.mediaDescriptions[1].rtpMaps.push_back({96, "VP8", 90000, {}});
    offer.mediaDescriptions[1].rtpMaps.push_back({97, "H264", 90000, {}});
    offer.mediaDescriptions[1].formats = {"96", "97"};

    return offer;
  };

  SECTION("basic audio+video offer produces correct answer")
  {
    auto offer = makeOffer();
    auto answer = OfferAnswer::createAnswer(offer);

    REQUIRE(answer.version == 0);
    REQUIRE(answer.sessionName == "-");
    REQUIRE_FALSE(answer.origin->sessId.empty());
    REQUIRE(answer.origin->sessVersion == "1");
    REQUIRE(answer.origin->username == "-");
    REQUIRE(answer.origin->address == "0.0.0.0");
    REQUIRE(answer.timeDescriptions.size() == 1);
    REQUIRE(answer.timeDescriptions[0].startTime == 0);
    REQUIRE(answer.timeDescriptions[0].stopTime == 0);
    REQUIRE(answer.iceOptions.size() == 1);
    REQUIRE(answer.iceOptions[0] == "trickle");
    REQUIRE(answer.mediaDescriptions.size() == 2);
    REQUIRE(answer.mediaDescriptions[0].mediaType == MediaType::AUDIO);
    REQUIRE(answer.mediaDescriptions[1].mediaType == MediaType::VIDEO);
    REQUIRE(answer.mediaDescriptions[0].port == 9);
    REQUIRE(answer.mediaDescriptions[1].port == 9);
  }

  SECTION("direction flipped")
  {
    auto offer = makeOffer();
    offer.mediaDescriptions[0].direction = Direction::SENDONLY;
    offer.mediaDescriptions[1].direction = Direction::RECVONLY;

    auto answer = OfferAnswer::createAnswer(offer);

    REQUIRE(answer.mediaDescriptions[0].direction == Direction::RECVONLY);
    REQUIRE(answer.mediaDescriptions[1].direction == Direction::SENDONLY);
  }

  SECTION("direction flipped — sendrecv stays sendrecv, inactive stays inactive")
  {
    auto offer = makeOffer();
    offer.mediaDescriptions[0].direction = Direction::SENDRECV;
    offer.mediaDescriptions[1].direction = Direction::INACTIVE;

    auto answer = OfferAnswer::createAnswer(offer);

    REQUIRE(answer.mediaDescriptions[0].direction == Direction::SENDRECV);
    REQUIRE(answer.mediaDescriptions[1].direction == Direction::INACTIVE);
  }

  SECTION("mid values copied from offer")
  {
    auto offer = makeOffer();
    auto answer = OfferAnswer::createAnswer(offer);

    REQUIRE(answer.mediaDescriptions[0].mid.value() == "0");
    REQUIRE(answer.mediaDescriptions[1].mid.value() == "1");
  }

  SECTION("createAnswer is non-BUNDLE-aware: no a=group in the answer (RFC 8843 §7.3)")
  {
    // createAnswer does NOT copy the offer's a=group. Echoing a=group:BUNDLE
    // would name the mids of port-0 rejected sections (RFC 8843 §7.3.3(a) MUST
    // NOT), and this function implements none of §7.3's positive answerer
    // obligations. A non-BUNDLE answer (no a=group, per-m= ports) is conformant.
    auto offer = makeOffer();
    REQUIRE(offer.groups.size() == 1); // offer carries a=group:BUNDLE

    auto answer = OfferAnswer::createAnswer(offer);

    REQUIRE(answer.groups.empty()); // mutation guard: restoring the copy fails here
  }

  SECTION("answerer's ICE credentials used (not offerer's)")
  {
    auto offer = makeOffer();

    AnswerOptions answerOpts;
    answerOpts.iceUfrag = "answerufrag1";
    answerOpts.icePwd = "answerpwd1234567890123";

    auto answer = OfferAnswer::createAnswer(offer, answerOpts);

    REQUIRE(answer.iceUfrag.value() == "answerufrag1");
    REQUIRE(answer.icePwd.value() == "answerpwd1234567890123");
    REQUIRE(answer.iceUfrag.value() != offer.iceUfrag.value());
  }

  SECTION("answerer's ICE credentials auto-generated")
  {
    auto offer = makeOffer();
    auto answer = OfferAnswer::createAnswer(offer);

    REQUIRE(answer.iceUfrag.has_value());
    REQUIRE(answer.icePwd.has_value());
    REQUIRE(answer.iceUfrag.value() != offer.iceUfrag.value());
  }

  SECTION("answerer's fingerprint and setup used")
  {
    auto offer = makeOffer();

    AnswerOptions answerOpts;
    answerOpts.fingerprint = FingerprintAttribute{"sha-256", "DD:EE:FF"};
    answerOpts.dtlsSetup = SetupRole::ACTIVE;

    auto answer = OfferAnswer::createAnswer(offer, answerOpts);

    REQUIRE(answer.fingerprints.size() == 1);
    REQUIRE(answer.fingerprints[0].fingerprint == "DD:EE:FF");
    REQUIRE(answer.setup.has_value());
    REQUIRE(answer.setup.value() == SetupRole::ACTIVE);
  }

  SECTION("supportedMedia provided — only matching codecs in answer")
  {
    auto offer = makeOffer();

    AnswerOptions answerOpts;
    answerOpts.iceUfrag = "au";
    answerOpts.icePwd = "ap1234567890123456789012";
    // Answerer supports opus (with different PT) and VP8
    answerOpts.supportedMedia = MediaDescription{};
    answerOpts.supportedMedia->rtpMaps = std::vector<RtpMapAttribute>{
      {120, "opus", 48000, std::uint8_t(2)},
      {100, "VP8", 90000, {}}
    };

    auto answer = OfferAnswer::createAnswer(offer, answerOpts);

    // Audio: only opus matched (answerer PT 120)
    REQUIRE(answer.mediaDescriptions[0].rtpMaps.size() == 1);
    REQUIRE(answer.mediaDescriptions[0].rtpMaps[0].encodingName == "opus");
    REQUIRE(answer.mediaDescriptions[0].rtpMaps[0].payloadType == 120);
    REQUIRE(answer.mediaDescriptions[0].formats.size() == 1);
    REQUIRE(answer.mediaDescriptions[0].formats[0] == "120");

    // Video: only VP8 matched (answerer PT 100)
    REQUIRE(answer.mediaDescriptions[1].rtpMaps.size() == 1);
    REQUIRE(answer.mediaDescriptions[1].rtpMaps[0].encodingName == "VP8");
    REQUIRE(answer.mediaDescriptions[1].rtpMaps[0].payloadType == 100);
    REQUIRE(answer.mediaDescriptions[1].formats.size() == 1);
    REQUIRE(answer.mediaDescriptions[1].formats[0] == "100");
  }

  SECTION("no codec overlap — media section rejected (port=0, direction=INACTIVE)")
  {
    auto offer = makeOffer();

    AnswerOptions answerOpts;
    answerOpts.iceUfrag = "au";
    answerOpts.icePwd = "ap1234567890123456789012";
    // Answerer only supports G722 — no overlap with offer
    answerOpts.supportedMedia = MediaDescription{};
    answerOpts.supportedMedia->rtpMaps = std::vector<RtpMapAttribute>{
      {9, "G722", 8000, std::uint8_t(1)}
    };

    auto answer = OfferAnswer::createAnswer(offer, answerOpts);

    // Both audio and video rejected (no match)
    REQUIRE(answer.mediaDescriptions[0].port == 0);
    REQUIRE(answer.mediaDescriptions[0].direction == Direction::INACTIVE);
    REQUIRE(answer.mediaDescriptions[1].port == 0);
    REQUIRE(answer.mediaDescriptions[1].direction == Direction::INACTIVE);
  }

  SECTION("supportedMedia not provided — all offered codecs accepted")
  {
    auto offer = makeOffer();

    AnswerOptions answerOpts;
    answerOpts.iceUfrag = "au";
    answerOpts.icePwd = "ap1234567890123456789012";

    auto answer = OfferAnswer::createAnswer(offer, answerOpts);

    // Audio: all offered codecs accepted
    REQUIRE(answer.mediaDescriptions[0].rtpMaps.size() == 2);
    REQUIRE(answer.mediaDescriptions[0].rtpMaps[0].encodingName == "opus");
    REQUIRE(answer.mediaDescriptions[0].rtpMaps[1].encodingName == "PCMU");

    // Video: all offered codecs accepted
    REQUIRE(answer.mediaDescriptions[1].rtpMaps.size() == 2);
    REQUIRE(answer.mediaDescriptions[1].rtpMaps[0].encodingName == "VP8");
    REQUIRE(answer.mediaDescriptions[1].rtpMaps[1].encodingName == "H264");
  }

  SECTION("rejectMediaTypes — specified types rejected with port=0")
  {
    auto offer = makeOffer();

    AnswerOptions answerOpts;
    answerOpts.iceUfrag = "au";
    answerOpts.icePwd = "ap1234567890123456789012";
    answerOpts.rejectMediaTypes = {MediaType::VIDEO};

    auto answer = OfferAnswer::createAnswer(offer, answerOpts);

    // Audio accepted
    REQUIRE(answer.mediaDescriptions[0].port == 9);
    REQUIRE(answer.mediaDescriptions[0].mediaType == MediaType::AUDIO);

    // Video rejected
    REQUIRE(answer.mediaDescriptions[1].port == 0);
    REQUIRE(answer.mediaDescriptions[1].direction == Direction::INACTIVE);
    REQUIRE(answer.mediaDescriptions[1].mediaType == MediaType::VIDEO);
  }

  SECTION("mixed media — offer has audio+video+data, reject video, accept audio+data")
  {
    OfferOptions offerOpts;
    offerOpts.iceUfrag = "offerufrag";
    offerOpts.icePwd = "offerpwd12345678901234";
    offerOpts.dataChannel = true;
    auto offer = OfferAnswer::createOffer(offerOpts);

    // Add codecs to audio and video
    offer.mediaDescriptions[0].rtpMaps.push_back({111, "opus", 48000, std::uint8_t(2)});
    offer.mediaDescriptions[0].formats = {"111"};
    offer.mediaDescriptions[1].rtpMaps.push_back({96, "VP8", 90000, {}});
    offer.mediaDescriptions[1].formats = {"96"};

    AnswerOptions answerOpts;
    answerOpts.iceUfrag = "au";
    answerOpts.icePwd = "ap1234567890123456789012";
    answerOpts.rejectMediaTypes = {MediaType::VIDEO};

    auto answer = OfferAnswer::createAnswer(offer, answerOpts);

    REQUIRE(answer.mediaDescriptions.size() == 3);

    // Audio accepted
    REQUIRE(answer.mediaDescriptions[0].port == 9);
    REQUIRE(answer.mediaDescriptions[0].mediaType == MediaType::AUDIO);

    // Video rejected
    REQUIRE(answer.mediaDescriptions[1].port == 0);
    REQUIRE(answer.mediaDescriptions[1].direction == Direction::INACTIVE);

    // Data channel accepted
    REQUIRE(answer.mediaDescriptions[2].port == 9);
    REQUIRE(answer.mediaDescriptions[2].mediaType == MediaType::APPLICATION);
  }

  SECTION("data channel section copied correctly")
  {
    OfferOptions offerOpts;
    offerOpts.audio = false;
    offerOpts.video = false;
    offerOpts.dataChannel = true;
    offerOpts.iceUfrag = "offerufrag";
    offerOpts.icePwd = "offerpwd12345678901234";
    auto offer = OfferAnswer::createOffer(offerOpts);

    AnswerOptions answerOpts;
    answerOpts.iceUfrag = "au";
    answerOpts.icePwd = "ap1234567890123456789012";

    auto answer = OfferAnswer::createAnswer(offer, answerOpts);

    REQUIRE(answer.mediaDescriptions.size() == 1);
    auto& dc = answer.mediaDescriptions[0];
    REQUIRE(dc.mediaType == MediaType::APPLICATION);
    REQUIRE(dc.port == 9);
    REQUIRE(dc.sctpPort.has_value());
    REQUIRE(dc.sctpPort.value() == 5000);
    REQUIRE(dc.maxMessageSize.has_value());
    REQUIRE(dc.maxMessageSize.value() == 262144);
    REQUIRE(dc.formats.size() == 1);
    REQUIRE(dc.formats[0] == "webrtc-datachannel");
    REQUIRE(dc.direction == Direction::SENDRECV);
  }

  SECTION("answer formats vector populated from accepted rtpMaps")
  {
    auto offer = makeOffer();

    AnswerOptions answerOpts;
    answerOpts.iceUfrag = "au";
    answerOpts.icePwd = "ap1234567890123456789012";

    auto answer = OfferAnswer::createAnswer(offer, answerOpts);

    // Audio: formats from rtpMaps
    REQUIRE(answer.mediaDescriptions[0].formats.size() == 2);
    REQUIRE(answer.mediaDescriptions[0].formats[0] == "111");
    REQUIRE(answer.mediaDescriptions[0].formats[1] == "0");

    // Video: formats from rtpMaps
    REQUIRE(answer.mediaDescriptions[1].formats.size() == 2);
    REQUIRE(answer.mediaDescriptions[1].formats[0] == "96");
    REQUIRE(answer.mediaDescriptions[1].formats[1] == "97");
  }

  SECTION("offer with empty mediaDescriptions produces answer with no media sections")
  {
    SessionDescription emptyOffer;
    emptyOffer.version = 0;
    emptyOffer.sessionName = "-";
    emptyOffer.timeDescriptions.push_back({0, 0, {}});
    emptyOffer.iceUfrag = "ou";
    emptyOffer.icePwd = "op1234567890123456789012";

    AnswerOptions answerOpts;
    answerOpts.iceUfrag = "au";
    answerOpts.icePwd = "ap1234567890123456789012";

    auto answer = OfferAnswer::createAnswer(emptyOffer, answerOpts);

    REQUIRE(answer.mediaDescriptions.empty());
    REQUIRE(answer.version == 0);
    REQUIRE(answer.sessionName == "-");
  }

  SECTION("serializes to valid SDP (parse succeeds with no errors)")
  {
    auto offer = makeOffer();

    AnswerOptions answerOpts;
    answerOpts.iceUfrag = "answerufrag1";
    answerOpts.icePwd = "answerpwd1234567890123";

    auto answer = OfferAnswer::createAnswer(offer, answerOpts);

    auto sdp = SdpSerializer::serialize(answer);
    auto result = SdpParser::parse(sdp);
    REQUIRE_FALSE(result.error.has_value());
    REQUIRE(result.value.has_value());
  }

  SECTION("rtcpMux copied from offer")
  {
    auto offer = makeOffer();
    offer.mediaDescriptions[0].rtcpMux = true;
    offer.mediaDescriptions[1].rtcpMux = false;

    AnswerOptions answerOpts;
    answerOpts.iceUfrag = "au";
    answerOpts.icePwd = "ap1234567890123456789012";

    auto answer = OfferAnswer::createAnswer(offer, answerOpts);

    REQUIRE(answer.mediaDescriptions[0].rtcpMux == true);
    REQUIRE(answer.mediaDescriptions[1].rtcpMux == false);
  }

  SECTION("mirror branch (no supportedMedia): fmtp + rtcp-fb echoed, extmap flipped")
  {
    auto offer = makeOffer();
    offer.mediaDescriptions[0].fmtps.push_back({111, "minptime=10;useinbandfec=1", {}});
    offer.mediaDescriptions[0].rtcpFeedbacks.push_back({"111", "transport-cc", {}});
    offer.mediaDescriptions[0].extMaps.push_back(
      {1, {}, "urn:ietf:params:rtp-hdrext:ssrc-audio-level", {}});

    AnswerOptions answerOpts;
    answerOpts.iceUfrag = "au";
    answerOpts.icePwd = "ap1234567890123456789012";

    auto answer = OfferAnswer::createAnswer(offer, answerOpts);

    // Capability-blind mirror: fmtp + rtcp-fb echoed (interim — a codec-aware
    // MUST-echo/MUST-NOT-echo policy is deferred to tracker 2026-09-02-4); the
    // extmap direction flip IS applied (offer had no qualifier on a sendrecv
    // stream => answer stays absent, RFC 8285 §7 — id reused).
    REQUIRE(answer.mediaDescriptions[0].fmtps.size() == 1);
    REQUIRE(answer.mediaDescriptions[0].fmtps[0].parameters == "minptime=10;useinbandfec=1");
    REQUIRE(answer.mediaDescriptions[0].rtcpFeedbacks.size() == 1);
    REQUIRE(answer.mediaDescriptions[0].extMaps.size() == 1);
    REQUIRE(answer.mediaDescriptions[0].extMaps[0].id == 1);
    REQUIRE_FALSE(answer.mediaDescriptions[0].extMaps[0].direction.has_value());
  }

  SECTION("supportedMedia: answer carries the ANSWERER's own fmtp/rtcp-fb, not the offerer's")
  {
    auto offer = makeOffer();
    offer.mediaDescriptions[0].fmtps.push_back({111, "minptime=10", {}});
    offer.mediaDescriptions[0].rtcpFeedbacks.push_back({"111", "transport-cc", {}});

    AnswerOptions answerOpts;
    answerOpts.iceUfrag = "au";
    answerOpts.icePwd = "ap1234567890123456789012";
    // Answerer remaps opus to PT 120 and declares its OWN fmtp + rtcp-fb.
    answerOpts.supportedMedia = MediaDescription{};
    answerOpts.supportedMedia->rtpMaps = std::vector<RtpMapAttribute>{
      {120, "opus", 48000, std::uint8_t(2)}
    };
    answerOpts.supportedMedia->fmtps.push_back({120, "useinbandfec=1", {}});
    answerOpts.supportedMedia->rtcpFeedbacks.push_back({"120", "transport-cc", {}});

    auto answer = OfferAnswer::createAnswer(offer, answerOpts);
    const auto& am = answer.mediaDescriptions[0];

    REQUIRE(am.rtpMaps.size() == 1);
    REQUIRE(am.rtpMaps[0].payloadType == 120);
    // fmtp is the ANSWERER's, keyed to the answerer PT — not the offer's 111.
    REQUIRE(am.fmtps.size() == 1);
    REQUIRE(am.fmtps[0].payloadType == 120);
    REQUIRE(am.fmtps[0].parameters == "useinbandfec=1");
    // rtcp-fb intersection: both declare transport-cc; emitted keyed to 120.
    REQUIRE(am.rtcpFeedbacks.size() == 1);
    REQUIRE(am.rtcpFeedbacks[0].payloadType == "120");
    REQUIRE(am.rtcpFeedbacks[0].type == "transport-cc");
  }
}

// ---------------------------------------------------------------------------
// T9: Round-trip
// ---------------------------------------------------------------------------

TEST_CASE("Round-trip: createOffer -> serialize -> parse -> createAnswer -> serialize -> parse",
           "[offer_answer][roundtrip]")
{
  OfferOptions offerOpts;
  offerOpts.iceUfrag = "rtufrag1";
  offerOpts.icePwd = "rtpwd12345678901234567890";
  offerOpts.fingerprint = FingerprintAttribute{"sha-256",
    "AA:BB:CC:DD:EE:FF:00:11:22:33:44:55:66:77:88:99:AA:BB:CC:DD:EE:FF:00:11:22:33:44:55:66:77:88:99"};
  offerOpts.dataChannel = true;

  auto offer = OfferAnswer::createOffer(offerOpts);

  // Add codecs
  offer.mediaDescriptions[0].rtpMaps.push_back({111, "opus", 48000, std::uint8_t(2)});
  offer.mediaDescriptions[0].formats.push_back("111");
  offer.mediaDescriptions[1].rtpMaps.push_back({96, "VP8", 90000, {}});
  offer.mediaDescriptions[1].formats.push_back("96");

  // Serialize and parse the offer
  auto offerSdp = SdpSerializer::serialize(offer);
  auto offerResult = SdpParser::parse(offerSdp);
  REQUIRE_FALSE(offerResult.error.has_value());
  REQUIRE(offerResult.value.has_value());

  // Create answer from parsed offer
  AnswerOptions answerOpts;
  answerOpts.iceUfrag = "rtanswer1";
  answerOpts.icePwd = "rtanswerpwd1234567890123";
  answerOpts.fingerprint = FingerprintAttribute{"sha-256",
    "11:22:33:44:55:66:77:88:99:AA:BB:CC:DD:EE:FF:00:11:22:33:44:55:66:77:88:99:AA:BB:CC:DD:EE:FF:00"};
  answerOpts.dtlsSetup = SetupRole::ACTIVE;

  auto answer = OfferAnswer::createAnswer(offerResult.value.value(), answerOpts);

  // Serialize and parse the answer
  auto answerSdp = SdpSerializer::serialize(answer);
  auto answerResult = SdpParser::parse(answerSdp);
  REQUIRE_FALSE(answerResult.error.has_value());
  REQUIRE(answerResult.value.has_value());

  // Verify answer structure
  auto& parsedAnswer = answerResult.value.value();
  REQUIRE(parsedAnswer.version == 0);
  REQUIRE(parsedAnswer.mediaDescriptions.size() == 3);
  REQUIRE(parsedAnswer.mediaDescriptions[0].mediaType == MediaType::AUDIO);
  REQUIRE(parsedAnswer.mediaDescriptions[1].mediaType == MediaType::VIDEO);
  REQUIRE(parsedAnswer.mediaDescriptions[2].mediaType == MediaType::APPLICATION);
}

// ---------------------------------------------------------------------------
// Edge cases from review
// ---------------------------------------------------------------------------

TEST_CASE("matchCodecs with duplicate codec entries in offer", "[offer_answer][codecs][edge]")
{
  MediaDescription offer;
  offer.rtpMaps.push_back({111, "opus", 48000, std::uint8_t(2)});
  offer.rtpMaps.push_back({112, "opus", 48000, std::uint8_t(2)});

  MediaDescription answer;
  answer.rtpMaps.push_back({96, "opus", 48000, std::uint8_t(2)});

  auto result = OfferAnswer::matchCodecs(offer, answer);
  // Answer has one opus entry, so result should have exactly one match
  REQUIRE(result.size() == 1);
  REQUIRE(result[0].payloadType == 96);
}

TEST_CASE("pruneUnusedCodecs with retain list containing PTs not present in media",
           "[offer_answer][codecs][edge]")
{
  MediaDescription media;
  media.rtpMaps.push_back({111, "opus", 48000, std::uint8_t(2)});
  media.formats = {"111"};

  // Retain list includes 111 (present) and 96 (not present) — should work fine
  OfferAnswer::pruneUnusedCodecs(media, {111, 96});

  REQUIRE(media.rtpMaps.size() == 1);
  REQUIRE(media.rtpMaps[0].payloadType == 111);
  REQUIRE(media.formats.size() == 1);
}

TEST_CASE("pruneUnusedCodecs with out-of-range format values", "[offer_answer][codecs][edge]")
{
  MediaDescription media;
  media.rtpMaps.push_back({111, "opus", 48000, std::uint8_t(2)});
  // "300" is > 127, should be treated like non-numeric (preserved)
  media.formats = {"111", "300"};

  OfferAnswer::pruneUnusedCodecs(media, {111});

  REQUIRE(media.rtpMaps.size() == 1);
  REQUIRE(media.formats.size() == 2);
  REQUIRE(media.formats[0] == "111");
  REQUIRE(media.formats[1] == "300");
}

TEST_CASE("createOffer with partial ICE credentials (only ufrag, no pwd)",
           "[offer_answer][offer][edge]")
{
  OfferOptions opts;
  opts.iceUfrag = "myufrag";
  // icePwd not set — both should be auto-generated (provided ufrag is discarded)
  auto offer = OfferAnswer::createOffer(opts);
  REQUIRE(offer.iceUfrag.has_value());
  REQUIRE(offer.icePwd.has_value());
  // The provided ufrag is discarded because icePwd was not provided
  REQUIRE(offer.iceUfrag.value() != "myufrag");
}

TEST_CASE("createAnswer with partial ICE credentials (only pwd, no ufrag)",
           "[offer_answer][answer][edge]")
{
  auto offer = OfferAnswer::createOffer();
  AnswerOptions answerOpts;
  answerOpts.icePwd = "mypwd123456789012345678";
  // iceUfrag not set — both should be auto-generated
  auto answer = OfferAnswer::createAnswer(offer, answerOpts);
  REQUIRE(answer.iceUfrag.has_value());
  REQUIRE(answer.icePwd.has_value());
  REQUIRE(answer.icePwd.value() != "mypwd123456789012345678");
}

TEST_CASE("createAnswer with offer containing disabled (port=0) media section",
           "[offer_answer][answer][edge]")
{
  OfferOptions offerOpts;
  offerOpts.iceUfrag = "ou";
  offerOpts.icePwd = "op1234567890123456789012";
  auto offer = OfferAnswer::createOffer(offerOpts);

  // Add codecs
  offer.mediaDescriptions[0].rtpMaps.push_back({111, "opus", 48000, std::uint8_t(2)});
  offer.mediaDescriptions[0].formats = {"111"};
  offer.mediaDescriptions[1].rtpMaps.push_back({96, "VP8", 90000, {}});
  offer.mediaDescriptions[1].formats = {"96"};

  // Disable video section in the offer
  offer.mediaDescriptions[1].port = 0;
  offer.mediaDescriptions[1].direction = Direction::INACTIVE;

  AnswerOptions answerOpts;
  answerOpts.iceUfrag = "au";
  answerOpts.icePwd = "ap1234567890123456789012";

  auto answer = OfferAnswer::createAnswer(offer, answerOpts);

  REQUIRE(answer.mediaDescriptions.size() == 2);
  // Audio should be accepted normally
  REQUIRE(answer.mediaDescriptions[0].port == 9);
  // A port-0 offered section MUST be answered with port 0 (RFC 3264 §8.2) and
  // marked INACTIVE — the createAnswer declined-section guard (tracker 2026-07-25-3).
  REQUIRE(answer.mediaDescriptions[1].port == 0);
  REQUIRE(answer.mediaDescriptions[1].direction == Direction::INACTIVE);
}

TEST_CASE("createAnswer rejects APPLICATION when in rejectMediaTypes",
           "[offer_answer][answer][edge]")
{
  OfferOptions offerOpts;
  offerOpts.audio = false;
  offerOpts.video = false;
  offerOpts.dataChannel = true;
  offerOpts.iceUfrag = "ou";
  offerOpts.icePwd = "op1234567890123456789012";
  auto offer = OfferAnswer::createOffer(offerOpts);

  AnswerOptions answerOpts;
  answerOpts.iceUfrag = "au";
  answerOpts.icePwd = "ap1234567890123456789012";
  answerOpts.rejectMediaTypes = {MediaType::APPLICATION};

  auto answer = OfferAnswer::createAnswer(offer, answerOpts);

  REQUIRE(answer.mediaDescriptions.size() == 1);
  REQUIRE(answer.mediaDescriptions[0].port == 0);
  REQUIRE(answer.mediaDescriptions[0].direction == Direction::INACTIVE);
  REQUIRE(answer.mediaDescriptions[0].mediaType == MediaType::APPLICATION);
}

TEST_CASE("createAnswer default setup is ACTIVE", "[offer_answer][answer][edge]")
{
  auto offer = OfferAnswer::createOffer();
  auto answer = OfferAnswer::createAnswer(offer);
  REQUIRE(answer.setup.has_value());
  REQUIRE(answer.setup.value() == SetupRole::ACTIVE);
}

TEST_CASE("createOffer default setup is ACTPASS", "[offer_answer][offer][edge]")
{
  auto offer = OfferAnswer::createOffer();
  REQUIRE(offer.setup.has_value());
  REQUIRE(offer.setup.value() == SetupRole::ACTPASS);
}

TEST_CASE("OfferAnswer: createOffer and createAnswer set no c= at either level",
          "[offer_answer][connection]")
{
  // Pins the documented scaffold contract (offer_answer.hpp): the connection
  // address is the caller's to supply, so the result is incomplete per RFC 4566
  // §5.7 until assigned. A change that added a default c= would silently
  // falsify the doc comment and change what effectiveConnection returns.
  SECTION("createOffer")
  {
    auto offer = OfferAnswer::createOffer();
    REQUIRE(!offer.connection.has_value());
    for (std::size_t i = 0; i < offer.mediaDescriptions.size(); ++i)
    {
      REQUIRE(!offer.mediaDescriptions[i].connection.has_value());
      REQUIRE(!offer.effectiveConnection(i).has_value());
    }
  }

  SECTION("createAnswer")
  {
    auto offer = OfferAnswer::createOffer();
    auto answer = OfferAnswer::createAnswer(offer);
    REQUIRE(!answer.connection.has_value());
    for (std::size_t i = 0; i < answer.mediaDescriptions.size(); ++i)
    {
      REQUIRE(!answer.mediaDescriptions[i].connection.has_value());
    }
  }
}

// ---------------------------------------------------------------------------
// Answerer-declared fmtp / rtcp-fb / extmap negotiation (tracker 2026-07-24-2).
// createAnswer's supportedMedia branch emits the ANSWERER's own attributes,
// intersected with the offer and keyed to the answerer PT (RFC 3264 §6,
// RFC 7587 §7.1, RFC 4585 §4.2, RFC 8285 §7).
// ---------------------------------------------------------------------------
TEST_CASE("createAnswer: answerer-declared attribute negotiation",
          "[offer_answer][codecs][fmtp][rtcp-fb][extmap]")
{
  using iora::sdp::AnswerOptions;
  using iora::sdp::Direction;
  using iora::sdp::ExtMapAttribute;
  using iora::sdp::FmtpAttribute;
  using iora::sdp::MediaDescription;
  using iora::sdp::MediaType;
  using iora::sdp::OfferAnswer;
  using iora::sdp::RtcpFbAttribute;
  using iora::sdp::RtpMapAttribute;
  using iora::sdp::SessionDescription;
  using iora::sdp::TransportProtocol;

  auto audioOffer = [](std::vector<std::string> fmts,
                       std::vector<RtpMapAttribute> rtpMaps)
  {
    SessionDescription offer;
    MediaDescription m;
    m.mediaType = MediaType::AUDIO;
    m.port = 5004;
    m.protocol = TransportProtocol::RTP_AVP;
    m.direction = Direction::SENDRECV;
    m.formats = std::move(fmts);
    m.rtpMaps = std::move(rtpMaps);
    offer.mediaDescriptions.push_back(std::move(m));
    return offer;
  };
  auto answererOpts = [](MediaDescription media)
  {
    AnswerOptions opts;
    opts.iceUfrag = "au";
    opts.icePwd = "ap1234567890123456789012";
    opts.supportedMedia = std::move(media);
    return opts;
  };

  SECTION("T2 opus directional divergence: answer reflects answerer fmtp, not offer's")
  {
    auto offer = audioOffer({"111"}, {{111, "opus", 48000, std::uint8_t(2)}});
    offer.mediaDescriptions[0].fmtps.push_back({111, "stereo=1;useinbandfec=1", {}});
    MediaDescription cap;
    cap.rtpMaps.push_back({111, "opus", 48000, std::uint8_t(2)});
    cap.fmtps.push_back({111, "stereo=0", {}});
    auto answer = OfferAnswer::createAnswer(offer, answererOpts(cap));
    const auto& am = answer.mediaDescriptions[0];
    REQUIRE(am.fmtps.size() == 1);
    REQUIRE(am.fmtps[0].payloadType == 111);
    REQUIRE(am.fmtps[0].parameters == "stereo=0");
  }

  SECTION("T3 telephone-event narrower set: answer carries the answerer's list")
  {
    auto offer = audioOffer({"101"}, {{101, "telephone-event", 8000, {}}});
    offer.mediaDescriptions[0].fmtps.push_back({101, "0-16", {}});
    MediaDescription cap;
    cap.rtpMaps.push_back({101, "telephone-event", 8000, {}});
    cap.fmtps.push_back({101, "0-15", {}});
    auto answer = OfferAnswer::createAnswer(offer, answererOpts(cap));
    const auto& am = answer.mediaDescriptions[0];
    REQUIRE(am.fmtps.size() == 1);
    REQUIRE(am.fmtps[0].parameters == "0-15");
  }

  SECTION("T4 telephone-event default: answerer declares no fmtp -> answer omits it")
  {
    auto offer = audioOffer({"101"}, {{101, "telephone-event", 8000, {}}});
    offer.mediaDescriptions[0].fmtps.push_back({101, "0-15", {}});
    MediaDescription cap;
    cap.rtpMaps.push_back({101, "telephone-event", 8000, {}});
    auto answer = OfferAnswer::createAnswer(offer, answererOpts(cap));
    REQUIRE(answer.mediaDescriptions[0].fmtps.empty());
  }

  SECTION("T6 rtcp-fb intersection: offer superset (nack, nack pli), answerer nack")
  {
    auto offer = audioOffer({"111"}, {{111, "opus", 48000, std::uint8_t(2)}});
    offer.mediaDescriptions[0].rtcpFeedbacks.push_back({"111", "nack", {}});
    offer.mediaDescriptions[0].rtcpFeedbacks.push_back({"111", "nack", std::string("pli")});
    MediaDescription cap;
    cap.rtpMaps.push_back({111, "opus", 48000, std::uint8_t(2)});
    cap.rtcpFeedbacks.push_back({"111", "nack", {}});
    auto answer = OfferAnswer::createAnswer(offer, answererOpts(cap));
    const auto& fb = answer.mediaDescriptions[0].rtcpFeedbacks;
    REQUIRE(fb.size() == 1);
    REQUIRE(fb[0].type == "nack");
    REQUIRE_FALSE(fb[0].subtype.has_value());
  }

  SECTION("T7 rtcp-fb '*' wildcard: both declare '*' -> answer keeps one '*'")
  {
    auto offer = audioOffer({"111"}, {{111, "opus", 48000, std::uint8_t(2)}});
    offer.mediaDescriptions[0].rtcpFeedbacks.push_back({"*", "transport-cc", {}});
    MediaDescription cap;
    cap.rtpMaps.push_back({111, "opus", 48000, std::uint8_t(2)});
    cap.rtcpFeedbacks.push_back({"*", "transport-cc", {}});
    auto answer = OfferAnswer::createAnswer(offer, answererOpts(cap));
    const auto& fb = answer.mediaDescriptions[0].rtcpFeedbacks;
    REQUIRE(fb.size() == 1);
    REQUIRE(fb[0].payloadType == "*");
    REQUIRE(fb[0].type == "transport-cc");
  }

  SECTION("T14 rtcp-fb (type,subtype): offer only generic nack, answerer nack pli -> dropped")
  {
    auto offer = audioOffer({"111"}, {{111, "opus", 48000, std::uint8_t(2)}});
    offer.mediaDescriptions[0].rtcpFeedbacks.push_back({"111", "nack", {}});
    MediaDescription cap;
    cap.rtpMaps.push_back({111, "opus", 48000, std::uint8_t(2)});
    cap.rtcpFeedbacks.push_back({"111", "nack", std::string("pli")});
    auto answer = OfferAnswer::createAnswer(offer, answererOpts(cap));
    REQUIRE(answer.mediaDescriptions[0].rtcpFeedbacks.empty());
  }

  SECTION("T15 rtcp-fb offer-'*' vs answerer-specific -> retained")
  {
    auto offer = audioOffer({"111"}, {{111, "opus", 48000, std::uint8_t(2)}});
    offer.mediaDescriptions[0].rtcpFeedbacks.push_back({"*", "transport-cc", {}});
    MediaDescription cap;
    cap.rtpMaps.push_back({111, "opus", 48000, std::uint8_t(2)});
    cap.rtcpFeedbacks.push_back({"111", "transport-cc", {}});
    auto answer = OfferAnswer::createAnswer(offer, answererOpts(cap));
    const auto& fb = answer.mediaDescriptions[0].rtcpFeedbacks;
    REQUIRE(fb.size() == 1);
    REQUIRE(fb[0].payloadType == "111");
    REQUIRE(fb[0].type == "transport-cc");
  }

  SECTION("T16 rtcp-fb answerer-'*' vs offer-specific -> emitted per-PT")
  {
    auto offer = audioOffer({"111"}, {{111, "opus", 48000, std::uint8_t(2)}});
    offer.mediaDescriptions[0].rtcpFeedbacks.push_back({"111", "nack", {}});
    MediaDescription cap;
    cap.rtpMaps.push_back({111, "opus", 48000, std::uint8_t(2)});
    cap.rtcpFeedbacks.push_back({"*", "nack", {}});
    auto answer = OfferAnswer::createAnswer(offer, answererOpts(cap));
    const auto& fb = answer.mediaDescriptions[0].rtcpFeedbacks;
    REQUIRE(fb.size() == 1);
    REQUIRE(fb[0].payloadType == "111");
    REQUIRE(fb[0].type == "nack");
  }

  SECTION("T8/T20 extmap direction: flip(offer sendrecv) intersect answerer recvonly")
  {
    auto offer = audioOffer({"111"}, {{111, "opus", 48000, std::uint8_t(2)}});
    offer.mediaDescriptions[0].extMaps.push_back(
      {2, {}, "urn:ietf:params:rtp-hdrext:ssrc-audio-level", {}});
    MediaDescription cap;
    cap.rtpMaps.push_back({111, "opus", 48000, std::uint8_t(2)});
    cap.extMaps.push_back(
      {7, Direction::RECVONLY, "urn:ietf:params:rtp-hdrext:ssrc-audio-level", {}});
    auto answer = OfferAnswer::createAnswer(offer, answererOpts(cap));
    const auto& ex = answer.mediaDescriptions[0].extMaps;
    REQUIRE(ex.size() == 1);
    REQUIRE(ex[0].id == 2); // offer id reused, not the answerer's 7
    REQUIRE(ex[0].direction.has_value());
    REQUIRE(ex[0].direction.value() == Direction::RECVONLY);
  }

  SECTION("T20b extmap incompatible directions -> extension dropped")
  {
    auto offer = audioOffer({"111"}, {{111, "opus", 48000, std::uint8_t(2)}});
    // offer sendonly -> flip -> recvonly; answerer sendonly -> intersect empty.
    offer.mediaDescriptions[0].extMaps.push_back(
      {3, Direction::SENDONLY, "urn:ietf:params:rtp-hdrext:sdes:mid", {}});
    MediaDescription cap;
    cap.rtpMaps.push_back({111, "opus", 48000, std::uint8_t(2)});
    cap.extMaps.push_back(
      {3, Direction::SENDONLY, "urn:ietf:params:rtp-hdrext:sdes:mid", {}});
    auto answer = OfferAnswer::createAnswer(offer, answererOpts(cap));
    REQUIRE(answer.mediaDescriptions[0].extMaps.empty());
  }

  SECTION("T10/T19 extmap URI intersection is case-sensitive")
  {
    auto offer = audioOffer({"111"}, {{111, "opus", 48000, std::uint8_t(2)}});
    offer.mediaDescriptions[0].extMaps.push_back({1, {}, "urn:ietf:params:rtp-hdrext:A", {}});
    offer.mediaDescriptions[0].extMaps.push_back({2, {}, "urn:ietf:params:rtp-hdrext:B", {}});
    MediaDescription cap;
    cap.rtpMaps.push_back({111, "opus", 48000, std::uint8_t(2)});
    cap.extMaps.push_back({5, {}, "urn:ietf:params:rtp-hdrext:A", {}});   // exact match
    cap.extMaps.push_back({6, {}, "urn:ietf:params:rtp-hdrext:b", {}});   // case differs
    auto answer = OfferAnswer::createAnswer(offer, answererOpts(cap));
    const auto& ex = answer.mediaDescriptions[0].extMaps;
    REQUIRE(ex.size() == 1);
    REQUIRE(ex[0].uri == "urn:ietf:params:rtp-hdrext:A");
    REQUIRE(ex[0].id == 1);
  }

  SECTION("T21 extmap: answerer declares none -> answer omits extmap")
  {
    auto offer = audioOffer({"111"}, {{111, "opus", 48000, std::uint8_t(2)}});
    offer.mediaDescriptions[0].extMaps.push_back({1, {}, "urn:ietf:params:rtp-hdrext:A", {}});
    MediaDescription cap;
    cap.rtpMaps.push_back({111, "opus", 48000, std::uint8_t(2)});
    auto answer = OfferAnswer::createAnswer(offer, answererOpts(cap));
    REQUIRE(answer.mediaDescriptions[0].extMaps.empty());
  }

  SECTION("T11 static-PT: no orphan attributes, PT unchanged")
  {
    auto offer = audioOffer({"0"}, {}); // rtpmap-less static PCMU
    offer.mediaDescriptions[0].rtcpFeedbacks.push_back({"0", "nack", {}});
    MediaDescription cap;
    cap.rtpMaps.push_back({0, "PCMU", 8000, std::uint8_t(1)});
    // answerer does not declare rtcp-fb -> intersection empty
    auto answer = OfferAnswer::createAnswer(offer, answererOpts(cap));
    const auto& am = answer.mediaDescriptions[0];
    REQUIRE(am.rtpMaps.size() == 1);
    REQUIRE(am.rtpMaps[0].payloadType == 0);
    REQUIRE(am.rtcpFeedbacks.empty());
    REQUIRE(am.fmtps.empty());
  }

  SECTION("T12 multi-remap: each attribute re-keys to its own answerer PT")
  {
    auto offer = audioOffer(
      {"111", "101"},
      {{111, "opus", 48000, std::uint8_t(2)}, {101, "telephone-event", 8000, {}}});
    offer.mediaDescriptions[0].fmtps.push_back({111, "useinbandfec=1", {}});
    offer.mediaDescriptions[0].fmtps.push_back({101, "0-15", {}});
    MediaDescription cap;
    cap.rtpMaps.push_back({120, "opus", 48000, std::uint8_t(2)});
    cap.rtpMaps.push_back({100, "telephone-event", 8000, {}});
    cap.fmtps.push_back({120, "useinbandfec=1", {}});
    cap.fmtps.push_back({100, "0-15", {}});
    auto answer = OfferAnswer::createAnswer(offer, answererOpts(cap));
    const auto& am = answer.mediaDescriptions[0];
    REQUIRE(am.fmtps.size() == 2);
    bool has120 = false, has100 = false;
    for (const auto& f : am.fmtps)
    {
      if (f.payloadType == 120) { has120 = true; REQUIRE(f.parameters == "useinbandfec=1"); }
      if (f.payloadType == 100) { has100 = true; REQUIRE(f.parameters == "0-15"); }
    }
    REQUIRE(has120);
    REQUIRE(has100);
  }

  SECTION("T22 flipExtmapDirection non-flip branches")
  {
    REQUIRE_FALSE(OfferAnswer::flipExtmapDirection(std::nullopt).has_value());
    REQUIRE(OfferAnswer::flipExtmapDirection(Direction::SENDRECV).value()
            == Direction::SENDRECV);
    REQUIRE(OfferAnswer::flipExtmapDirection(Direction::INACTIVE).value()
            == Direction::INACTIVE);
    REQUIRE(OfferAnswer::flipExtmapDirection(Direction::SENDONLY).value()
            == Direction::RECVONLY);
    REQUIRE(OfferAnswer::flipExtmapDirection(Direction::RECVONLY).value()
            == Direction::SENDONLY);
  }

  SECTION("T23 answerer declares no fmtp for a matched codec -> answer omits it")
  {
    auto offer = audioOffer({"111"}, {{111, "opus", 48000, std::uint8_t(2)}});
    offer.mediaDescriptions[0].fmtps.push_back({111, "stereo=1;useinbandfec=1", {}});
    MediaDescription cap;
    cap.rtpMaps.push_back({111, "opus", 48000, std::uint8_t(2)});
    auto answer = OfferAnswer::createAnswer(offer, answererOpts(cap));
    REQUIRE(answer.mediaDescriptions[0].fmtps.empty());
  }

  SECTION("T24 non-default telephone-event: answerer MUST emit an explicit list")
  {
    auto offer = audioOffer({"101"}, {{101, "telephone-event", 8000, {}}});
    offer.mediaDescriptions[0].fmtps.push_back({101, "0-16", {}});
    MediaDescription cap;
    cap.rtpMaps.push_back({101, "telephone-event", 8000, {}});
    cap.fmtps.push_back({101, "0-16", {}});
    auto answer = OfferAnswer::createAnswer(offer, answererOpts(cap));
    const auto& am = answer.mediaDescriptions[0];
    REQUIRE(am.fmtps.size() == 1);
    REQUIRE(am.fmtps[0].parameters == "0-16");
  }

  SECTION("rtcp-fb '*' subsumes a specific-PT entry of the same (type,subtype)")
  {
    // Two matched codecs; answerer declares BOTH '* nack' and a specific-PT
    // 'nack' — the specific expands during the codec loop, then the post-pass
    // drops it because the section-scoped '*' already covers it (RFC 4585 §5.1).
    auto offer = audioOffer(
      {"111", "0"},
      {{111, "opus", 48000, std::uint8_t(2)}, {0, "PCMU", 8000, std::uint8_t(1)}});
    offer.mediaDescriptions[0].rtcpFeedbacks.push_back({"*", "nack", {}});
    MediaDescription cap;
    cap.rtpMaps.push_back({111, "opus", 48000, std::uint8_t(2)});
    cap.rtpMaps.push_back({0, "PCMU", 8000, std::uint8_t(1)});
    cap.rtcpFeedbacks.push_back({"*", "nack", {}});
    cap.rtcpFeedbacks.push_back({"0", "nack", {}});
    auto answer = OfferAnswer::createAnswer(offer, answererOpts(cap));
    const auto& fb = answer.mediaDescriptions[0].rtcpFeedbacks;
    REQUIRE(fb.size() == 1);
    REQUIRE(fb[0].payloadType == "*");
    REQUIRE(fb[0].type == "nack");
  }

  SECTION("T8 matched flip retained: offer /sendonly, answerer sendrecv -> /recvonly")
  {
    auto offer = audioOffer({"111"}, {{111, "opus", 48000, std::uint8_t(2)}});
    offer.mediaDescriptions[0].extMaps.push_back(
      {4, Direction::SENDONLY, "urn:ietf:params:rtp-hdrext:A", {}});
    MediaDescription cap;
    cap.rtpMaps.push_back({111, "opus", 48000, std::uint8_t(2)});
    cap.extMaps.push_back({9, {}, "urn:ietf:params:rtp-hdrext:A", {}}); // answerer sendrecv
    auto answer = OfferAnswer::createAnswer(offer, answererOpts(cap));
    const auto& ex = answer.mediaDescriptions[0].extMaps;
    REQUIRE(ex.size() == 1);
    REQUIRE(ex[0].id == 4);
    REQUIRE(ex[0].direction.value() == Direction::RECVONLY);
  }

  SECTION("T8b matched flip retained (symmetric): offer /recvonly -> /sendonly")
  {
    auto offer = audioOffer({"111"}, {{111, "opus", 48000, std::uint8_t(2)}});
    offer.mediaDescriptions[0].extMaps.push_back(
      {4, Direction::RECVONLY, "urn:ietf:params:rtp-hdrext:A", {}});
    MediaDescription cap;
    cap.rtpMaps.push_back({111, "opus", 48000, std::uint8_t(2)});
    cap.extMaps.push_back({9, {}, "urn:ietf:params:rtp-hdrext:A", {}});
    auto answer = OfferAnswer::createAnswer(offer, answererOpts(cap));
    const auto& ex = answer.mediaDescriptions[0].extMaps;
    REQUIRE(ex.size() == 1);
    REQUIRE(ex[0].direction.value() == Direction::SENDONLY);
  }

  SECTION("T9 mirror-branch flip is discriminating: offer /sendonly -> answer /recvonly")
  {
    // No supportedMedia. Offer extmap carries an EXPLICIT direction so a buggy
    // verbatim copy (the pre-fix defect) would emit /sendonly and fail here.
    auto offer = audioOffer({"111"}, {{111, "opus", 48000, std::uint8_t(2)}});
    offer.mediaDescriptions[0].extMaps.push_back(
      {5, Direction::SENDONLY, "urn:ietf:params:rtp-hdrext:A", {}});
    AnswerOptions opts;
    opts.iceUfrag = "au";
    opts.icePwd = "ap1234567890123456789012";
    auto answer = OfferAnswer::createAnswer(offer, opts);
    const auto& ex = answer.mediaDescriptions[0].extMaps;
    REQUIRE(ex.size() == 1);
    REQUIRE(ex[0].id == 5);
    REQUIRE(ex[0].direction.value() == Direction::RECVONLY);
  }

  SECTION("M2 extmap absent direction inherits the m= stream direction")
  {
    // Sendonly stream, extmap with NO qualifier -> effective sendonly ->
    // flip -> recvonly; answerer sendonly => intersect(recvonly, sendonly) empty
    // => dropped (RFC 8285 §7). A value_or(SENDRECV) bug would keep it.
    auto offer = audioOffer({"111"}, {{111, "opus", 48000, std::uint8_t(2)}});
    offer.mediaDescriptions[0].direction = Direction::SENDONLY;
    offer.mediaDescriptions[0].extMaps.push_back(
      {6, {}, "urn:ietf:params:rtp-hdrext:A", {}});
    MediaDescription cap;
    cap.rtpMaps.push_back({111, "opus", 48000, std::uint8_t(2)});
    cap.extMaps.push_back({6, Direction::SENDONLY, "urn:ietf:params:rtp-hdrext:A", {}});
    auto answer = OfferAnswer::createAnswer(offer, answererOpts(cap));
    REQUIRE(answer.mediaDescriptions[0].extMaps.empty());
  }

  SECTION("ptime/maxptime: matched branch emits the answerer's own; mirror omits")
  {
    auto offer = audioOffer({"111"}, {{111, "opus", 48000, std::uint8_t(2)}});
    offer.mediaDescriptions[0].ptime = std::uint32_t(30);
    offer.mediaDescriptions[0].maxptime = std::uint32_t(60);

    MediaDescription cap;
    cap.rtpMaps.push_back({111, "opus", 48000, std::uint8_t(2)});
    cap.ptime = std::uint32_t(20);
    cap.maxptime = std::uint32_t(40);
    auto matched = OfferAnswer::createAnswer(offer, answererOpts(cap));
    REQUIRE(matched.mediaDescriptions[0].ptime.value() == 20);      // answerer's, not 30
    REQUIRE(matched.mediaDescriptions[0].maxptime.value() == 40);

    AnswerOptions blind;
    blind.iceUfrag = "au";
    blind.icePwd = "ap1234567890123456789012";
    auto mirror = OfferAnswer::createAnswer(offer, blind);
    REQUIRE_FALSE(mirror.mediaDescriptions[0].ptime.has_value());   // not echoed
    REQUIRE_FALSE(mirror.mediaDescriptions[0].maxptime.has_value());
  }

  SECTION("AnswerOptions::operator== compares supportedMedia")
  {
    AnswerOptions a;
    AnswerOptions b;
    REQUIRE(a == b);
    MediaDescription cap;
    cap.rtpMaps.push_back({111, "opus", 48000, std::uint8_t(2)});
    b.supportedMedia = cap;
    REQUIRE(a != b);            // differ only in supportedMedia
    a.supportedMedia = cap;
    REQUIRE(a == b);
  }

  SECTION("non-mutation: createAnswer leaves the answerer template unchanged")
  {
    auto offer = audioOffer({"111"}, {{111, "opus", 48000, std::uint8_t(2)}});
    offer.mediaDescriptions[0].rtcpFeedbacks.push_back({"*", "transport-cc", {}});
    MediaDescription cap;
    cap.rtpMaps.push_back({111, "opus", 48000, std::uint8_t(2)});
    cap.fmtps.push_back({111, "useinbandfec=1", {}});
    cap.rtcpFeedbacks.push_back({"111", "transport-cc", {}});
    cap.extMaps.push_back({7, {}, "urn:ietf:params:rtp-hdrext:A", {}});
    auto opts = answererOpts(cap);
    const auto before = opts.supportedMedia;
    (void)OfferAnswer::createAnswer(offer, opts);
    REQUIRE(opts.supportedMedia == before);
  }
}

// ---------------------------------------------------------------------------
// createAnswer is non-BUNDLE-aware (tracker 2026-07-25-2, disposition C).
// It never copies the offer's a=group attributes: echoing a=group:BUNDLE would
// name port-0 rejected sections (RFC 8843 §7.3.3(a)) and copying a=group:LS
// would assert lip-sync across a rejected/INACTIVE stream (RFC 5888 §7; an
// answerer omits an unsupported group per §9.2); the function implements none of
// RFC 8843 §7.3's positive answerer obligations. A non-BUNDLE answer (no
// a=group, per-m= ports) is fully conformant.
// ---------------------------------------------------------------------------
TEST_CASE("createAnswer: non-BUNDLE-aware — no a=group emitted",
          "[offer_answer][bundle][group]")
{
  // Types resolve via the file-scope `using namespace iora::sdp;`.
  auto twoSectionOffer = [](const std::string& groupSemantics)
  {
    SessionDescription offer;
    MediaDescription a;
    a.mediaType = MediaType::AUDIO;
    a.port = 5004;
    a.protocol = TransportProtocol::RTP_AVP;
    a.direction = Direction::SENDRECV;
    a.formats = {"0"};
    a.rtpMaps.push_back({0, "PCMU", 8000, std::uint8_t(1)});
    a.mid = "0";
    MediaDescription v;
    v.mediaType = MediaType::VIDEO;
    v.port = 5006;
    v.protocol = TransportProtocol::RTP_AVP;
    v.direction = Direction::SENDRECV;
    v.formats = {"96"};
    v.rtpMaps.push_back({96, "VP8", 90000, {}});
    v.mid = "1";
    offer.mediaDescriptions.push_back(std::move(a));
    offer.mediaDescriptions.push_back(std::move(v));
    GroupAttribute g;
    g.semantics = groupSemantics;
    g.mids = {"0", "1"};
    offer.groups.push_back(std::move(g));
    return offer;
  };

  SECTION("BUNDLE offer, no rejection -> no a=group, but mids preserved (RFC 5888 §9.2)")
  {
    auto offer = twoSectionOffer("BUNDLE");
    auto answer = OfferAnswer::createAnswer(offer);
    REQUIRE(answer.groups.empty());
    // Dropping the group must NOT drop the a=mid attributes (RFC 5888 §9.2).
    REQUIRE(answer.mediaDescriptions.size() == 2);
    REQUIRE(answer.mediaDescriptions[0].mid.value() == "0");
    REQUIRE(answer.mediaDescriptions[1].mid.value() == "1");
  }

  SECTION("BUNDLE offer, video rejected via rejectMediaTypes -> no group, video port 0, no bundle-only")
  {
    auto offer = twoSectionOffer("BUNDLE");
    // a=bundle-only is unmodeled (tracker 2026-09-02-5) — it lands in generic
    // attributes; a rejected section must not carry it (RFC 8843 §7.3.3(c)).
    offer.mediaDescriptions[1].genericAttributes.push_back({"bundle-only", std::nullopt});
    AnswerOptions opts;
    opts.rejectMediaTypes = {MediaType::VIDEO};
    auto answer = OfferAnswer::createAnswer(offer, opts);
    REQUIRE(answer.groups.empty());
    REQUIRE(answer.mediaDescriptions[1].port == 0);         // video rejected
    REQUIRE(answer.mediaDescriptions[1].direction == Direction::INACTIVE);
    REQUIRE(answer.mediaDescriptions[0].port != 0);         // audio accepted
    // rejectEcho drops genericAttributes, so no a=bundle-only leaks into the reject.
    const auto& videoGas = answer.mediaDescriptions[1].genericAttributes;
    REQUIRE(std::none_of(videoGas.begin(), videoGas.end(),
                         [](const auto& ga) { return ga.name == "bundle-only"; }));
  }

  SECTION("LS group is also dropped (RFC 5888 §9.2 — answerer omits an unimplemented group)")
  {
    auto offer = twoSectionOffer("LS");
    auto answer = OfferAnswer::createAnswer(offer);
    REQUIRE(answer.groups.empty());
  }

  SECTION("m=image section in a BUNDLE offer -> rejected, no group")
  {
    auto offer = twoSectionOffer("BUNDLE");
    offer.mediaDescriptions[1].mediaType = MediaType::IMAGE;
    auto answer = OfferAnswer::createAnswer(offer);
    REQUIRE(answer.groups.empty());
    REQUIRE(answer.mediaDescriptions[1].port == 0);
  }

  SECTION("UNKNOWN-profile section in a BUNDLE offer -> rejected, no group")
  {
    auto offer = twoSectionOffer("BUNDLE");
    // Unrecognized <proto> => hasUnknownProfile() reject site (distinct from IMAGE).
    offer.mediaDescriptions[1].protocol = TransportProtocol::UNKNOWN;
    offer.mediaDescriptions[1].rawProtocol = "SOME/WEIRD/PROFILE";
    auto answer = OfferAnswer::createAnswer(offer);
    REQUIRE(answer.groups.empty());
    REQUIRE(answer.mediaDescriptions[1].port == 0);
  }

  SECTION("supportedMedia with no codec overlap -> section rejected, no group")
  {
    auto offer = twoSectionOffer("BUNDLE");
    AnswerOptions opts;
    opts.supportedMedia = MediaDescription{};
    // Answerer supports only G722 — no overlap with PCMU/VP8 -> matched.empty path.
    opts.supportedMedia->rtpMaps.push_back({9, "G722", 8000, std::uint8_t(1)});
    auto answer = OfferAnswer::createAnswer(offer, opts);
    REQUIRE(answer.groups.empty());
    REQUIRE(answer.mediaDescriptions[0].port == 0);
    REQUIRE(answer.mediaDescriptions[0].direction == Direction::INACTIVE);
  }

  SECTION("round-trip: createOffer(bundle) -> createAnswer -> serialize -> no a=group on the wire")
  {
    iora::sdp::OfferOptions offerOpts;
    offerOpts.iceUfrag = "offerufrag";
    offerOpts.icePwd = "offerpwd12345678901234";
    auto offer = OfferAnswer::createOffer(offerOpts);
    offer.mediaDescriptions[0].rtpMaps.push_back({0, "PCMU", 8000, std::uint8_t(1)});
    offer.mediaDescriptions[0].formats = {"0"};
    auto answer = OfferAnswer::createAnswer(offer);
    REQUIRE(answer.groups.empty());

    const std::string sdp = SdpSerializer::serialize(answer);
    REQUIRE(sdp.find("a=group") == std::string::npos); // no group line on the wire
    auto parsed = SdpParser::parse(sdp);
    REQUIRE(parsed.hasValue());
    REQUIRE(parsed.value->groups.empty());
    // m= count preserved through the round-trip.
    REQUIRE(parsed.value->mediaDescriptions.size() == answer.mediaDescriptions.size());
  }
}

// ---------------------------------------------------------------------------
// T10: createOffer scaffold formats contract + serializer active-empty guard
// (tracker 2026-07-25-4). createOffer scaffolds RTP sections WITHOUT formats;
// the caller must populate them. An active (port != 0) empty-formats section is
// rendered as a REJECTED stream (port 0) by the serializer rather than
// advertising a placeholder codec on a live line.
// ---------------------------------------------------------------------------

TEST_CASE("createOffer scaffold leaves RTP formats empty (contract)",
          "[offer_answer][offer][formats]")
{
  SECTION("E.1 default: audio and video formats are empty, data channel is not")
  {
    OfferOptions opts;
    opts.dataChannel = true;
    auto offer = OfferAnswer::createOffer(opts);
    REQUIRE(offer.mediaDescriptions.size() == 3);
    // RTP sections: caller must populate (mutation: seeding a format fails this).
    REQUIRE(offer.mediaDescriptions[0].mediaType == MediaType::AUDIO);
    REQUIRE(offer.mediaDescriptions[0].formats.empty());
    REQUIRE(offer.mediaDescriptions[1].mediaType == MediaType::VIDEO);
    REQUIRE(offer.mediaDescriptions[1].formats.empty());
    // Data channel is self-complete.
    REQUIRE(offer.mediaDescriptions[2].formats == std::vector<std::string>{"webrtc-datachannel"});
  }

  SECTION("E.1 audio-only and video-only scaffolds leave formats empty")
  {
    OfferOptions audioOnly;
    audioOnly.video = false;
    auto a = OfferAnswer::createOffer(audioOnly);
    REQUIRE(a.mediaDescriptions.size() == 1);
    REQUIRE(a.mediaDescriptions[0].mediaType == MediaType::AUDIO);
    REQUIRE(a.mediaDescriptions[0].formats.empty());

    OfferOptions videoOnly;
    videoOnly.audio = false;
    auto v = OfferAnswer::createOffer(videoOnly);
    REQUIRE(v.mediaDescriptions.size() == 1);
    REQUIRE(v.mediaDescriptions[0].mediaType == MediaType::VIDEO);
    REQUIRE(v.mediaDescriptions[0].formats.empty());
  }
}

TEST_CASE("createOffer populated then serialized is valid SDP",
          "[offer_answer][offer][serialize]")
{
  SECTION("E.2 populate both sections -> exact m= lines, reparses")
  {
    auto offer = OfferAnswer::createOffer();
    offer.mediaDescriptions[0].rtpMaps.push_back({111, "opus", 48000, std::uint8_t(2)});
    offer.mediaDescriptions[0].formats.push_back("111");
    offer.mediaDescriptions[1].rtpMaps.push_back({96, "VP8", 90000, {}});
    offer.mediaDescriptions[1].formats.push_back("96");

    const std::string sdp = SdpSerializer::serialize(offer);
    // Line-scoped exact assertions (NOT a whole-body find(" 0"), which would
    // false-match "t=0 0").
    REQUIRE(sdp.find("m=audio 9 UDP/TLS/RTP/SAVPF 111\r\n") != std::string::npos);
    REQUIRE(sdp.find("m=video 9 UDP/TLS/RTP/SAVPF 96\r\n") != std::string::npos);
    // No line rendered rejected.
    REQUIRE(sdp.find("m=audio 0 ") == std::string::npos);
    REQUIRE(sdp.find("m=video 0 ") == std::string::npos);

    auto parsed = SdpParser::parse(sdp);
    REQUIRE(parsed.hasValue());
  }
}

TEST_CASE("serializer renders an active empty-formats section as rejected",
          "[offer_answer][serialize][guard]")
{
  SECTION("E.3 serialize(createOffer()) default -> both RTP lines port 0")
  {
    const std::string sdp = SdpSerializer::serialize(OfferAnswer::createOffer());
    // Guard core: active (port 9) empty-formats scaffold coerced to port 0.
    // MUTATION: emitting the original port 9 would fail these exact-line asserts.
    const auto audioPos = sdp.find("m=audio 0 UDP/TLS/RTP/SAVPF 0\r\n");
    REQUIRE(audioPos != std::string::npos);
    REQUIRE(sdp.find("m=video 0 UDP/TLS/RTP/SAVPF 0\r\n") != std::string::npos);
    // The scaffold did NOT emit an active (port 9) line advertising PT 0.
    REQUIRE(sdp.find("m=audio 9 ") == std::string::npos);
    REQUIRE(sdp.find("m=video 9 ") == std::string::npos);
    // a=mid retained (RFC 8843 keeps mid on rejected members).
    REQUIRE(sdp.find("a=mid:0\r\n") != std::string::npos);
    REQUIRE(sdp.find("a=mid:1\r\n") != std::string::npos);
    // Only the port token is coerced: direction is left as-is (a=sendrecv on a
    // port-0 line; harmless but documented, not the a=inactive idiom). Scope the
    // assertion to the rejected audio block: a=sendrecv must appear after the
    // m=audio 0 line and before the next m= line.
    const auto nextMPos = sdp.find("\r\nm=", audioPos + 1);
    const auto sendrecvPos = sdp.find("a=sendrecv\r\n", audioPos);
    REQUIRE(sendrecvPos != std::string::npos);
    REQUIRE(sendrecvPos < nextMPos);

    auto parsed = SdpParser::parse(sdp);
    REQUIRE(parsed.hasValue());
  }

  SECTION("E.5 guard fires on an active empty-formats section (unit)")
  {
    MediaDescription md;
    md.mediaType = MediaType::AUDIO;
    md.port = 9; // ACTIVE + empty formats -> coerced to 0
    md.protocol = TransportProtocol::UDP_TLS_RTP_SAVPF;
    const std::string section = SdpSerializer::serializeMediaSection(md);
    REQUIRE(section.find("m=audio 0 UDP/TLS/RTP/SAVPF 0\r\n") != std::string::npos);
  }

  SECTION("E.4 legitimate port-0 removal is unchanged (over-fix guard)")
  {
    MediaDescription md;
    md.mediaType = MediaType::AUDIO;
    md.port = 0; // already rejected: guard must NOT be the reason for the ' 0'
    md.protocol = TransportProtocol::UDP_TLS_RTP_SAVPF;
    const std::string section = SdpSerializer::serializeMediaSection(md);
    REQUIRE(section.find("m=audio 0 UDP/TLS/RTP/SAVPF 0\r\n") != std::string::npos);
    auto parsed = SdpParser::parse(
        "v=0\r\no=- 1 1 IN IP4 0.0.0.0\r\ns=-\r\nt=0 0\r\n" + section);
    REQUIRE(parsed.hasValue());
  }

  SECTION("E.7 default createOffer BUNDLE: group retained, both members port 0")
  {
    // This is the RFC 8843 §7.2.1-NONCONFORMANT black-hole rendering (the suggested
    // offerer-tagged m= section ends up zero-port): documented misuse output, NOT a
    // valid BUNDLE offer. The serializer is deliberately not BUNDLE-aware.
    const std::string sdp = SdpSerializer::serialize(OfferAnswer::createOffer());
    REQUIRE(sdp.find("a=group:BUNDLE 0 1\r\n") != std::string::npos);
    REQUIRE(sdp.find("m=audio 0 UDP/TLS/RTP/SAVPF 0\r\n") != std::string::npos);
    REQUIRE(sdp.find("m=video 0 UDP/TLS/RTP/SAVPF 0\r\n") != std::string::npos);
  }

  SECTION("E.8 data channel section never hits the guard")
  {
    OfferOptions opts;
    opts.audio = false;
    opts.video = false;
    opts.dataChannel = true;
    const std::string sdp = SdpSerializer::serialize(OfferAnswer::createOffer(opts));
    REQUIRE(sdp.find("webrtc-datachannel") != std::string::npos);
    REQUIRE(sdp.find("m=application 0 ") == std::string::npos);
  }

  SECTION("E.9 mixed partial population: audio active, video rejected")
  {
    auto offer = OfferAnswer::createOffer();
    offer.mediaDescriptions[0].rtpMaps.push_back({111, "opus", 48000, std::uint8_t(2)});
    offer.mediaDescriptions[0].formats.push_back("111");
    // video left unpopulated on purpose
    const std::string sdp = SdpSerializer::serialize(offer);
    // Audio stays active (a surviving non-zero-port tag, so this avoids E.7's
    // all-zero §7.2.1 defect); video rendered rejected.
    REQUIRE(sdp.find("m=audio 9 UDP/TLS/RTP/SAVPF 111\r\n") != std::string::npos);
    REQUIRE(sdp.find("m=video 0 UDP/TLS/RTP/SAVPF 0\r\n") != std::string::npos);
    // No PCMU-on-video: the active video line advertising PT 0 must not appear.
    REQUIRE(sdp.find("m=video 9 ") == std::string::npos);
    // The group is still RFC 8843 §7.5.3-NONCONFORMANT: the serializer is not
    // BUNDLE-aware, so the disabled member's mid (1) is NOT stripped from the group.
    REQUIRE(sdp.find("a=group:BUNDLE 0 1\r\n") != std::string::npos);
  }
}

TEST_CASE("createAnswer formats contract differs from createOffer",
          "[offer_answer][answer][formats]")
{
  SECTION("E.6a createAnswer of a well-formed parsed offer -> active fmt present")
  {
    auto offerRes = SdpParser::parse(
        "v=0\r\no=- 1 1 IN IP4 0.0.0.0\r\ns=-\r\nt=0 0\r\n"
        "m=audio 5004 RTP/AVP 0\r\na=rtpmap:0 PCMU/8000\r\n");
    REQUIRE(offerRes.hasValue());
    auto answer = OfferAnswer::createAnswer(*offerRes.value);
    REQUIRE(answer.mediaDescriptions.size() == 1);
    // Echoed from the offer -> active answer section carries >=1 fmt.
    REQUIRE_FALSE(answer.mediaDescriptions[0].formats.empty());
  }

  SECTION("E.6b createAnswer of an unpopulated createOffer scaffold propagates empty")
  {
    OfferOptions opts;
    opts.video = false; // single section keeps the assertion crisp
    auto scaffold = OfferAnswer::createOffer(opts);
    REQUIRE(scaffold.mediaDescriptions[0].formats.empty());
    auto answer = OfferAnswer::createAnswer(scaffold);
    REQUIRE(answer.mediaDescriptions.size() == 1);
    REQUIRE(answer.mediaDescriptions[0].formats.empty());
    // Serializes as rejected, not as an active PT-0 advertisement.
    const std::string sdp = SdpSerializer::serialize(answer);
    REQUIRE(sdp.find("m=audio 0 UDP/TLS/RTP/SAVPF 0\r\n") != std::string::npos);
  }
}

TEST_CASE("T-U2d-20 the public rejectedAnswerMedia, called from outside OfferAnswer",
          "[offer_answer][rejectedAnswerMedia][T-U2d-20]")
{
  SECTION("(a) audio with an rtpmap: port 0, INACTIVE, media, proto, formats and mid only")
  {
    MediaDescription offered;
    offered.mediaType = MediaType::AUDIO;
    offered.port = 49170;
    offered.protocol = TransportProtocol::RTP_AVP;
    offered.formats = {"0", "8"};
    offered.mid = "a";
    offered.direction = Direction::SENDRECV;
    offered.rtpMaps.push_back({0, "PCMU", 8000, std::uint8_t(1)});

    const MediaDescription rejected = OfferAnswer::rejectedAnswerMedia(offered);

    MediaDescription expected;
    expected.mediaType = MediaType::AUDIO;
    expected.port = 0;
    expected.protocol = TransportProtocol::RTP_AVP;
    expected.formats = {"0", "8"};
    expected.mid = "a";
    expected.direction = Direction::INACTIVE;
    CHECK(rejected == expected);
    CHECK(rejected.rtpMaps.empty());
  }

  SECTION("(b) an unknown media and proto keep their raw tokens")
  {
    MediaDescription offered;
    offered.mediaType = MediaType::UNKNOWN;
    offered.rawMediaType = "foo";
    offered.port = 5000;
    offered.protocol = TransportProtocol::UNKNOWN;
    offered.rawProtocol = "X/Y";
    offered.formats = {"z"};

    const MediaDescription rejected = OfferAnswer::rejectedAnswerMedia(offered);

    CHECK(rejected.rawMediaType == "foo");
    CHECK(rejected.rawProtocol == "X/Y");
    CHECK(rejected.formats == std::vector<std::string>{"z"});
    const std::string section = SdpSerializer::serializeMediaSection(rejected);
    CHECK(section.find("m=foo 0 X/Y z\r\n") == 0);
  }

  SECTION("(c) an empty format list stays empty; the serializer writes one placeholder")
  {
    MediaDescription offered;
    offered.mediaType = MediaType::AUDIO;
    offered.port = 5004;
    offered.protocol = TransportProtocol::RTP_AVP;

    const MediaDescription rejected = OfferAnswer::rejectedAnswerMedia(offered);

    CHECK(rejected.formats.empty());
    const std::string section = SdpSerializer::serializeMediaSection(rejected);
    CHECK(section.find("m=audio 0 RTP/AVP 0\r\n") == 0);
  }
}
