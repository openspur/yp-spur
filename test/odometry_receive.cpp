// Copyright (c) 2026 The YP-Spur Authors, except where otherwise indicated.
//
// Permission is hereby granted, free of charge, to any person obtaining a copy
// of this software and associated documentation files (the "Software"), to
// deal in the Software without restriction, including without limitation the
// rights to use, copy, modify, merge, publish, distribute, sublicense, and/or
// sell copies of the Software, and to permit persons to whom the Software is
// furnished to do so, subject to the following conditions:
//
// The above copyright notice and this permission notice shall be included in
// all copies or substantial portions of the Software.
//
// THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
// IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
// FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL
// THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
// LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
// OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
// SOFTWARE.

#include <algorithm>
#include <string>
#include <vector>

#include <gtest/gtest.h>

extern "C"
{
#include <ypspur/communication.h>
#include <ypspur/odometry.h>
#include <ypspur/param.h>
#include <ypspur/ssm_spur_handler.h>
}

namespace
{
std::vector<short> g_written_cnt1;
std::vector<short> g_written_odometry_enc0;
int g_hook_count;

void countHook(const OdometryPtr, const ErrorStatePtr)
{
  g_hook_count++;
}
}  // namespace

extern "C" void write_ypspurSSM(
    int odometry_updated, int receive_count,
    Odometry* odm_log, int readdata_num, Short_2Char* cnt1_log, Short_2Char* cnt2_log,
    Short_2Char* pwm1_log, Short_2Char* pwm2_log, int ad_log[][8])
{
  const int odm_num = std::min(odometry_updated, ODOMETRY_LOG_LEN);
  for (int i = 0; i < odm_num; i++)
  {
    g_written_odometry_enc0.push_back(odm_log[(odometry_updated - odm_num + i) % ODOMETRY_LOG_LEN].enc[0]);
  }
  const int num = std::min(readdata_num, ODOMETRY_LOG_LEN);
  for (int i = 0; i < num; i++)
  {
    g_written_cnt1.push_back(cnt1_log[(readdata_num - num + i) % ODOMETRY_LOG_LEN].integer);
  }
}

class OdometryReceiveTest : public ::testing::TestWithParam<int>
{
protected:
  void SetUp() override
  {
    ParametersPtr param = get_param_ptr();
    param->ad_num = 0;
    param->dio_num = 0;
    param->num_motor_enable = 2;
    param->motor_enable[0] = 1;
    param->motor_enable[1] = 1;
    param->device_version = 10;
    enable_state(YP_STATE_MOTOR);
    enable_state(YP_STATE_VELOCITY);
    enable_state(YP_STATE_BODY);

    g_written_cnt1.clear();
    g_written_odometry_enc0.clear();
    g_hook_count = 0;
    set_odometry_hook(countHook);
  }
  void TearDown() override
  {
    set_odometry_hook(nullptr);
  }

  static std::string packetsWithSequenceAsCount(const int num)
  {
    std::string buf;
    for (int seq = 0; seq < num; seq++)
    {
      const unsigned char raw[8] = {
          static_cast<unsigned char>(seq >> 8), static_cast<unsigned char>(seq & 0xFF),
          0, 0, 0, 0, 0, 0};
      unsigned char encoded[16];
      const int len = encode(raw, sizeof(raw), encoded, sizeof(encoded));
      buf += static_cast<char>(COMMUNICATION_START_BYTE);
      buf.append(reinterpret_cast<char*>(encoded), len);
      buf += static_cast<char>(COMMUNICATION_END_BYTE);
    }
    return buf;
  }
};

TEST_P(OdometryReceiveTest, KeepsLatestLogs)
{
  const int num = GetParam();
  std::string buf = packetsWithSequenceAsCount(num);

  ASSERT_EQ(odometry_receive(&buf[0], buf.size(), 0.0, nullptr), 1);

  EXPECT_EQ(g_hook_count, num);
  std::vector<short> expected;
  for (int seq = std::max(0, num - ODOMETRY_LOG_LEN); seq < num; seq++)
  {
    expected.push_back(seq);
  }
  EXPECT_EQ(g_written_cnt1, expected);
  EXPECT_EQ(g_written_odometry_enc0, expected);
}

// serial_recieve() reads up to 4000 bytes at once, which holds 307 of these 13-byte packets
INSTANTIATE_TEST_CASE_P(
    PacketNum, OdometryReceiveTest,
    ::testing::Values(1, ODOMETRY_LOG_LEN, ODOMETRY_LOG_LEN + 1, 307));

int main(int argc, char** argv)
{
  testing::InitGoogleTest(&argc, argv);

  return RUN_ALL_TESTS();
}
