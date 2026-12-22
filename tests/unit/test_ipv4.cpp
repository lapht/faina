// SPDX-License-Identifier: GPL-3.0-or-later
#include <gtest/gtest.h>

#include "faina/ipv4.hpp"

using namespace faina;

TEST(Ipv4, ParsesStrictDottedQuad) {
  EXPECT_EQ(Ipv4::parse("192.168.1.10")->value, 0xC0A8010Au);
  EXPECT_EQ(Ipv4::parse("0.0.0.0")->value, 0u);
  EXPECT_EQ(Ipv4::parse("255.255.255.255")->value, 0xFFFFFFFFu);
  for (const char* bad : {"", "1.2.3", "1.2.3.4.5", "256.1.1.1", "01.2.3.4", "1.2.3.4 ", "a.b.c.d", "1..2.3", "1.2.3.-4",
                          "1234.1.1.1"})
    EXPECT_FALSE(Ipv4::parse(bad)) << bad;
  EXPECT_EQ(Ipv4{0x7F000001u}.str(), "127.0.0.1");
}

TEST(Cidr, ParsesAndNormalizes) {
  auto c = Cidr::parse("192.168.1.77/24");
  ASSERT_TRUE(c);
  EXPECT_EQ(c->str(), "192.168.1.0/24");
  EXPECT_EQ(c->size(), 256u);
  EXPECT_EQ(c->hosts().size(), 254u);
  EXPECT_EQ(c->broadcast().str(), "192.168.1.255");
  EXPECT_TRUE(c->contains(*Ipv4::parse("192.168.1.200")));
  EXPECT_FALSE(c->contains(*Ipv4::parse("192.168.2.1")));
  EXPECT_EQ(Cidr::parse("10.0.0.1")->prefix, 32);
  EXPECT_EQ(Cidr::parse("10.0.0.1/32")->hosts().size(), 1u);
  EXPECT_EQ(Cidr::parse("10.0.0.0/31")->hosts().size(), 2u);
  for (const char* bad : {"10.0.0.0/33", "10.0.0.0/", "10.0.0.0/x", "10.0.0/8", "10.0.0.0/-1"})
    EXPECT_FALSE(Cidr::parse(bad)) << bad;
}

TEST(Classify, Scopes) {
  EXPECT_EQ(classify(*Ipv4::parse("127.0.0.1")), AddressScope::Loopback);
  EXPECT_EQ(classify(*Ipv4::parse("10.1.2.3")), AddressScope::Private);
  EXPECT_EQ(classify(*Ipv4::parse("172.16.0.1")), AddressScope::Private);
  EXPECT_EQ(classify(*Ipv4::parse("172.32.0.1")), AddressScope::Public);
  EXPECT_EQ(classify(*Ipv4::parse("192.168.0.1")), AddressScope::Private);
  EXPECT_EQ(classify(*Ipv4::parse("169.254.10.1")), AddressScope::LinkLocal);
  EXPECT_EQ(classify(*Ipv4::parse("100.64.0.1")), AddressScope::SharedCgnat);
  EXPECT_EQ(classify(*Ipv4::parse("198.51.100.7")), AddressScope::Reserved);
  EXPECT_EQ(classify(*Ipv4::parse("224.0.0.251")), AddressScope::Reserved);
  EXPECT_EQ(classify(*Ipv4::parse("8.8.8.8")), AddressScope::Public);
}

TEST(SubnetInfo, Calculator) {
  auto s = subnetInfo("192.168.1.77/26");
  ASSERT_TRUE(s);
  EXPECT_EQ(s->cidr.str(), "192.168.1.64/26");
  EXPECT_EQ(s->mask.str(), "255.255.255.192");
  EXPECT_EQ(s->wildcard.str(), "0.0.0.63");
  EXPECT_EQ(s->broadcast.str(), "192.168.1.127");
  EXPECT_EQ(s->firstHost->str(), "192.168.1.65");
  EXPECT_EQ(s->lastHost->str(), "192.168.1.126");
  EXPECT_EQ(s->usableHosts, 62u);
  auto m = subnetInfo("10.0.0.5 255.255.0.0");
  ASSERT_TRUE(m);
  EXPECT_EQ(m->cidr.str(), "10.0.0.0/16");
  EXPECT_EQ(subnetInfo("10.0.0.5 255.0.255.0").error().id, "error.invalid_netmask");
  EXPECT_EQ(subnetInfo("nonsense").error().id, "error.invalid_subnet");
  EXPECT_EQ(subnetInfo("1.2.3.4/32")->usableHosts, 1u);
  EXPECT_EQ(subnetInfo("1.2.3.4/31")->usableHosts, 2u);
  EXPECT_EQ(subnetInfo("0.0.0.0/0")->addresses, 4294967296ull);
}

TEST(TargetPolicy, LocalByDefaultPublicNeedsAuthorization) {
  TargetPolicy p;
  EXPECT_TRUE(checkTarget(*Cidr::parse("192.168.1.0/24"), p));
  EXPECT_TRUE(checkTarget(*Cidr::parse("127.0.0.1/32"), p));
  EXPECT_EQ(checkTarget(*Cidr::parse("8.8.8.8/32"), p).error().id, "error.target_public_requires_authorization");
  EXPECT_EQ(checkTarget(*Cidr::parse("100.64.0.1/32"), p).error().id, "error.target_public_requires_authorization");
  EXPECT_EQ(checkTarget(*Cidr::parse("10.0.0.0/16"), p).error().id, "error.network_too_large");
  EXPECT_EQ(checkTarget(*Cidr::parse("224.0.0.1/32"), p).error().id, "error.target_reserved");
  EXPECT_EQ(checkTarget(*Cidr::parse("0.0.0.0/32"), p).error().id, "error.target_reserved");
  p.allowPublic = true;
  EXPECT_TRUE(checkTarget(*Cidr::parse("8.8.8.8/32"), p));
  EXPECT_EQ(checkTarget(*Cidr::parse("255.255.255.255/32"), p).error().id, "error.target_reserved");
  p.maxAddresses = 65536;
  EXPECT_TRUE(checkTarget(*Cidr::parse("10.0.0.0/16"), p));
}
