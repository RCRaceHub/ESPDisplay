#pragma once
struct NetworkClient {};
struct NetworkClientSecure : NetworkClient {
  void useBuiltinCACertBundle() {}
};
