/*
 * Copyright (C) 2026 The Android Open Source Project
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *      http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

#include "connection.h"
#include "connection_grpc/connection_manager.h"
#include "connection_test_utils.h"

#include <gtest/gtest.h>

#include <future>
#include <memory>
#include <vector>

namespace android::sdv::dt::agent::test {

class GrpcConnectionBaseTest : public ::testing::Test {
protected:
    void SetUp() override {
        server_manager_ =
                CreateGrpcConnectionManager(IPAddressV4::GetLocal().value(), std::nullopt);
        client_manager_ =
                CreateGrpcConnectionManager(IPAddressV4::GetLocal().value(), std::nullopt);

        server_manager_->Listen(std::ref(accept_callback_));
    }

    void TearDown() override {
        client_connection_.reset();
        server_connection_.reset();
        client_manager_->Shutdown();
        server_manager_->Shutdown();
    }

    void EstablishConnection() {
        const auto& server_ip = server_manager_->GetLocalIp();
        auto server_port = server_manager_->GetListenPort();
        ASSERT_TRUE(server_port != 0);
        SocketAddressV4 server_addr(server_ip, server_port);

        // Get and validate client connection.
        client_connection_ =
                client_manager_->Connect(server_addr, "localhost", std::ref(connect_callback_));
        ASSERT_NE(client_connection_.get(), nullptr);
        ASSERT_TRUE(connect_callback_.GetConnectResult().isOk());

        // Get and validate server connection.
        server_connection_ = accept_callback_.GetNextConnection();
        ASSERT_NE(server_connection_.get(), nullptr);
    }

    std::unique_ptr<ConnectionManager> server_manager_;
    std::unique_ptr<ConnectionManager> client_manager_;
    TestAcceptCallback accept_callback_;
    TestConnectCallback connect_callback_;
    IConnectionHolder server_connection_;
    IConnectionHolder client_connection_;
};

TEST_F(GrpcConnectionBaseTest, ConnectAndDisconnect) {
    EstablishConnection();
    // Disconnect is handled in TearDown.
}

TEST_F(GrpcConnectionBaseTest, SendAndReceiveData_ClientToServer) {
    EstablishConnection();

    uint8_t send_buffer[] = {'h', 'e', 'l', 'l', 'o'};

    ASSERT_TRUE(client_connection_->SendData(send_buffer, sizeof(send_buffer)));

    auto received = server_connection_->ReceiveData();
    ASSERT_EQ(received.size(), sizeof(send_buffer));
    EXPECT_EQ(memcmp(received.data(), send_buffer, sizeof(send_buffer)), 0);
}

TEST_F(GrpcConnectionBaseTest, SendAndReceiveData_ServerToClient) {
    EstablishConnection();

    uint8_t send_buffer[] = {'w', 'o', 'r', 'l', 'd'};

    ASSERT_TRUE(server_connection_->SendData(send_buffer, sizeof(send_buffer)));

    auto received = client_connection_->ReceiveData();
    ASSERT_EQ(received.size(), sizeof(send_buffer));
    EXPECT_EQ(memcmp(received.data(), send_buffer, sizeof(send_buffer)), 0);
}

TEST_F(GrpcConnectionBaseTest, SendAndReceiveLargeData) {
    EstablishConnection();

    constexpr size_t kLargeSize = 1024 * 1024;  // 1MB
    std::vector<char> send_buffer(kLargeSize);
    for (size_t i = 0; i < kLargeSize; ++i) {
        send_buffer[i] = static_cast<char>(i % 256);
    }

    ASSERT_TRUE(client_connection_->SendData(send_buffer.data(), send_buffer.size()));

    auto received = server_connection_->ReceiveData();
    ASSERT_EQ(received.size(), kLargeSize);
    EXPECT_EQ(memcmp(received.data(), send_buffer.data(), kLargeSize), 0);
}

TEST_F(GrpcConnectionBaseTest, AuthenticatedIdentityWithoutSsl) {
    EstablishConnection();
    EXPECT_FALSE(client_connection_->AuthenticatedIdentity().has_value());
    EXPECT_FALSE(server_connection_->AuthenticatedIdentity().has_value());
    EXPECT_FALSE(client_connection_->AuthenticatedVmName().has_value());
    EXPECT_FALSE(server_connection_->AuthenticatedVmName().has_value());
}

}  // namespace android::sdv::dt::agent::test
