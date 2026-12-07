# TankTroubleServer

TankTrouble 的联机服务端负责大厅、2–4 人房间和对战计分。玩家使用 Linux 桌面客户端加入房间。服务端在前台运行，账号昵称和累计得分保存在 MariaDB 中。[桌面客户端](https://github.com/xiaopeng-he/TankTrouble)

## 在 Debian 13 amd64 安装

下载 `tanktrouble-server_0.1.0_amd64.deb`。在准备托管游戏的电脑上安装服务端和本机数据库。

```bash
sudo apt update
sudo apt install ./tanktrouble-server_0.1.0_amd64.deb mariadb-server
sudo systemctl enable --now mariadb
```

首次安装时，创建专用系统账号和数据库。下面的本机配置使用 Unix 套接字认证，MariaDB 根据启动游戏服务的系统账号授权。

```bash
sudo adduser --system --group --home /var/lib/tanktrouble tanktrouble
sudo mariadb <<'SQL'
CREATE DATABASE tank_trouble CHARACTER SET utf8mb4;
CREATE USER 'tanktrouble'@'localhost' IDENTIFIED VIA unix_socket;
GRANT ALL PRIVILEGES ON tank_trouble.* TO 'tanktrouble'@'localhost';
SQL
sudo -H -u tanktrouble tanktrouble-server
```

看到监听地址和端口后就可以加入。首次启动会在该数据库中创建 `user_info` 表。按 Ctrl+C 停服，再次启动时继续使用已有昵称和累计分数。

## 客户端如何加入

在桌面客户端选择 **多人对战**，填写昵称、服务器 IPv4 地址和 TCP 端口。本机可填写 `127.0.0.1` 和 `8080`。同一局域网的其他电脑填写服务器的局域网地址。服务器防火墙须允许玩家访问 TCP 8080 和 UDP 8081。进入大厅后创建房间，玩家分别加入同一房间，坐满即开局。

大厅最多保留 10 个房间。最后一位玩家离开时房间关闭。大厅已满时，新房间可以替换最早建立且从未有人加入的空房间。每回合使用新迷宫。各出生点沿通道至少相隔四格，炮口朝向可行驶的方向，两辆车之间至少要转一次弯。联网物体快照在原有坦克和炮弹之后，按坦克顺序各附一个剩余弹药字节。

## 运行配置

在启动进程的环境中设置以下变量。更换游戏端口时，客户端填写新的 TCP 端口，防火墙同时放行紧随其后的 UDP 端口。

| 变量 | 默认值 | 用途 |
| --- | --- | --- |
| `TANKTROUBLE_BIND_ADDRESS` | `0.0.0.0` | 监听的 IPv4 地址。本机专用可设为 `127.0.0.1` |
| `TANKTROUBLE_PORT` | `8080` | TCP 端口，可选 1–65534，UDP 使用该端口加一 |
| `TANKTROUBLE_DB_HOST` | `localhost` | MariaDB 主机，Linux 上的 localhost 使用 Unix 套接字 |
| `TANKTROUBLE_DB_PORT` | `3306` | 使用 TCP 连接数据库时的端口 |
| `TANKTROUBLE_DB_NAME` | `tank_trouble` | 已建立并授予游戏账号访问权限的数据库 |
| `TANKTROUBLE_DB_USER` | `tanktrouble` | 数据库账号 |
| `TANKTROUBLE_DB_PASSWORD` | 空 | 使用密码认证时提供 |
| `MYSQL_UNIX_PORT` | MariaDB 系统默认值 | 使用自定义数据库 Unix 套接字时填写完整路径 |

在远程数据库上先建立数据库并授予账号建表及读写权限，然后通过服务进程的环境提供主机、账号和密码。可用 Bash 在启动终端输入密码。

```bash
export TANKTROUBLE_DB_HOST=db.example.org
export TANKTROUBLE_DB_USER=tanktrouble
read -rs -p 'MariaDB password: ' TANKTROUBLE_DB_PASSWORD && echo
export TANKTROUBLE_DB_PASSWORD
tanktrouble-server
```

可用 `tanktrouble-server --help` 和 `--version` 检查安装。服务端会按可执行文件的位置查找 `/usr/share/tanktrouble-server/` 下的 `rules.json` 和 `schema.sql`，从任意工作目录都可以启动。每次启动都会检查数据表，已有记录保存在数据库里。

## 从源代码构建

在 Debian 13 amd64 上安装工具链与 MariaDB 的开发库。源码依赖两个固定版本的子模块 ev 和 tinyorm。

```bash
sudo apt install git build-essential cmake libmariadb-dev-compat
git clone --branch feat/maze-spawns --recurse-submodules https://github.com/xiaopeng-he/TankTroubleServer.git
cd TankTroubleServer
cmake -S . -B build -DBUILD_TESTING=ON
cmake --build build --parallel
ctest --test-dir build --output-on-failure
cpack --config build/CPackConfig.cmake -G DEB -B build/packages
```

也可以直接运行 `./build/tanktrouble-server`。数据库准备和环境变量与安装包相同。CMake 把规则文件复制到构建目录。生成的 Debian 包在 `build/packages/`。

## 源码结构

- `game/` 实现迷宫、坦克、炮弹和碰撞。
- `model/` 定义昵称和累计分数的数据模型。
- `protocol/` 定义客户端和服务端使用的消息与编解码器。
- `server/Server.cc` 负责网络收发，并将数据库读写交给线程池。
- `server/Manager.cc` 管理大厅、加入和退出房间。`server/GameRoom.cc` 驱动房间内的物理模拟与回合结算。
- `tests/` 包含回合结算、沿墙驾驶、迷宫出生点以及真实协议回归检查。
