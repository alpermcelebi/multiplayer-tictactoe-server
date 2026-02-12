#include <cstdlib>
#include <fcntl.h>
#include <iostream>
#include <poll.h>
#include <string>
#include <sys/socket.h>
#include <sys/types.h>
#include <unistd.h>
#include <vector>

#include "game_structs.h"
#include <sys/wait.h>
extern "C" {
#include "print_output.h"
}
#define PIPE(fd) socketpair(AF_UNIX, SOCK_STREAM, PF_UNIX, fd)

struct Player {
  char character;
  int arg_count;
  std::string executable;
  std::vector<std::string> args;
  int pipe_fd[2];
  pid_t pid;
};

void readConfiguration(int &grid_width, int &grid_height, int &streak_size,
                       int &player_count, std::vector<Player> &players) {
  if (!(std::cin >> grid_width >> grid_height >> streak_size >> player_count)) {
    std::cerr << "Error: Invalid input format.\n";
    exit(1);
  }
  players.resize(player_count);
  for (int i = 0; i < player_count; i++) {
    Player &player = players[i];
    if (!(std::cin >> player.character >> player.arg_count)) {
      std::cerr << "Error: Invalid player input format.\n";
      exit(1);
    }
    if (!(std::cin >> player.executable)) {
      std::cerr << "Error: Missing executable for player " << player.character
                << "\n";
      exit(1);
    }
    player.args.clear();
    for (int j = 0; j < player.arg_count; j++) {
      std::string arg;
      if (!(std::cin >> arg)) {
        std::cerr << "Error: Missing argument for player " << player.character
                  << "\n";
        exit(1);
      }
      player.args.push_back(arg);
    }
    player.args.insert(player.args.begin(), player.executable);
  }
}

void forkPlayers(std::vector<Player> &players) {
  for (auto &player : players) {
    if (PIPE(player.pipe_fd) < 0) {
      perror("socketpair failed");
      exit(1);
    }
    pid_t pid = fork();
    if (pid < 0) {
      perror("fork failed");
      exit(1);
    }
    if (pid == 0) {
      close(player.pipe_fd[0]);
      dup2(player.pipe_fd[1], STDIN_FILENO);
      dup2(player.pipe_fd[1], STDOUT_FILENO);
      close(player.pipe_fd[1]);
      std::vector<char *> c_args;
      for (auto &arg : player.args) {
        c_args.push_back(const_cast<char *>(arg.c_str()));
      }
      c_args.push_back(nullptr);
      execvp(player.executable.c_str(), c_args.data());
    } else {
      player.pid = pid;
      close(player.pipe_fd[1]);
    }
  }
}

bool isGridFull(std::vector<std::vector<char>> &grid) {
  for (auto &row : grid) {
    for (char cell : row) {
      if (cell == '.')
        return false;
    }
  }
  return true;
}

bool winnerExists(std::vector<std::vector<char>> &grid, int streak_size) {
  int rows = grid.size();
  int cols = rows > 0 ? grid[0].size() : 0;

  // Horizontal
  for (int y = 0; y < rows; y++) {
    for (int x = 0; x <= cols - streak_size; x++) {
      char first = grid[y][x];
      if (first == '.')
        continue;
      bool streak = true;
      for (int k = 1; k < streak_size; k++) {
        if (grid[y][x + k] != first) {
          streak = false;
          break;
        }
      }
      if (streak)
        return true;
    }
  }

  // Vertical
  for (int x = 0; x < cols; x++) {
    for (int y = 0; y <= rows - streak_size; y++) {
      char first = grid[y][x];
      if (first == '.')
        continue;
      bool streak = true;
      for (int k = 1; k < streak_size; k++) {
        if (grid[y + k][x] != first) {
          streak = false;
          break;
        }
      }
      if (streak)
        return true;
    }
  }

  // Diagonal (top-left to bottom-right)
  for (int y = 0; y <= rows - streak_size; y++) {
    for (int x = 0; x <= cols - streak_size; x++) {
      char first = grid[y][x];
      if (first == '.')
        continue;
      bool streak = true;
      for (int k = 1; k < streak_size; k++) {
        if (grid[y + k][x + k] != first) {
          streak = false;
          break;
        }
      }
      if (streak)
        return true;
    }
  }

  // Diagonal (top-right to bottom-left)
  for (int y = 0; y <= rows - streak_size; y++) {
    for (int x = streak_size - 1; x < cols; x++) {
      char first = grid[y][x];
      if (first == '.')
        continue;
      bool streak = true;
      for (int k = 1; k < streak_size; k++) {
        if (grid[y + k][x - k] != first) {
          streak = false;
          break;
        }
      }
      if (streak)
        return true;
    }
  }

  return false;
}

bool isValidMove(std::vector<std::vector<char>> &grid, coordinate pos) {
  return pos.x >= 0 && pos.x < (int)grid[0].size() && pos.y >= 0 &&
         pos.y < (int)grid.size() && grid[pos.y][pos.x] == '.';
}

std::vector<gd> getFilledGridData(std::vector<std::vector<char>> &grid) {
  std::vector<gd> filled;
  for (int y = 0; y < (int)grid.size(); y++) {
    for (int x = 0; x < (int)grid[y].size(); x++) {
      if (grid[y][x] != '.') {
        filled.push_back({{x, y}, grid[y][x]});
      }
    }
  }
  return filled;
}
void sendResultMessage(int fd, pid_t pid, smt type, int success,
                       std::vector<gd> &filled) {
  sm result_msg;
  result_msg.type = type;
  result_msg.success = success;
  result_msg.filled_count = filled.size();

  // Create server message print structure for logging
  smp server_msg_print;
  server_msg_print.process_id = pid;
  server_msg_print.server_message = &result_msg;

  // Convert filled vector to array of grid updates for logging
  std::vector<gu> grid_updates;
  for (const auto &gd : filled) {
    grid_updates.push_back({gd.position, gd.character});
  }

  // Log the RESULT message with grid updates
  print_output(NULL, &server_msg_print, grid_updates.data(),
               grid_updates.size());

  // Write the message to the player's pipe
  write(fd, &result_msg, sizeof(result_msg));

  // Follow with grid data if there are any filled positions
  if (!filled.empty()) {
    write(fd, filled.data(), filled.size() * sizeof(gd));
  }
}

void sendEndMessage(std::vector<Player> &players, char winner) {
  for (auto &player : players) {
    sm end_msg;
    end_msg.type = END;
    end_msg.success = (winner == player.character) ? 1 : 0;
    end_msg.filled_count = 0;

    // Log the END message using print_output
    smp server_msg_print;
    server_msg_print.process_id = player.pid;
    server_msg_print.server_message = &end_msg;
    print_output(NULL, &server_msg_print, NULL, 0);

    // Write the message to the player's pipe
    write(player.pipe_fd[0], &end_msg, sizeof(end_msg));
  }
}

void server(std::vector<std::vector<char>> &grid, std::vector<Player> &players,
            int streak_size, std::vector<gd> &filled) {
  std::vector<pollfd> poll_fds(players.size());
  size_t p_size = players.size();

  for (size_t i = 0; i < p_size; ++i) {
    poll_fds[i].fd = players[i].pipe_fd[0];
    poll_fds[i].events = POLLIN;
  }

  while (!isGridFull(grid) && !winnerExists(grid, streak_size)) {
    int ret = poll(poll_fds.data(), poll_fds.size(), 1); // 1 ms timeout
    if (ret < 0) {
      perror("poll failed");
      exit(1);
    }
    for (size_t i = 0; i < p_size; ++i) {
      if (poll_fds[i].revents & POLLIN) {
        cm msg;
        ssize_t total_read = 0;
        char *buffer = reinterpret_cast<char *>(&msg);
        while (total_read < sizeof(cm)) {
          ssize_t bytes = read(players[i].pipe_fd[0], buffer + total_read,
                               sizeof(cm) - total_read);
          if (bytes <= 0)
            break;
          total_read += bytes;
        }
        if (total_read != sizeof(cm))
          continue;

        cmp client_msg = {players[i].pid, &msg};
        print_output(&client_msg, NULL, NULL, 0);

        if (msg.type == START) {
          // Send current filled data (no grid scan needed)
          sendResultMessage(players[i].pipe_fd[0], players[i].pid, RESULT, 0,
                            filled);
        } else if (msg.type == MARK) {
          if (isValidMove(grid, msg.position)) {
            // Update grid and append to filled
            grid[msg.position.y][msg.position.x] = players[i].character;
            filled.push_back(
                {{msg.position.x, msg.position.y}, players[i].character});

            // Check for winner and send updated filled data
            sendResultMessage(players[i].pipe_fd[0], players[i].pid, RESULT, 1,
                              filled);
            if (winnerExists(grid, streak_size)) {
              sendEndMessage(players, players[i].character);
              printf("Winner: Player%c\n", players[i].character);
              return;
            }
          } else {
            // Send existing filled data (no change)
            sendResultMessage(players[i].pipe_fd[0], players[i].pid, RESULT, 0,
                              filled);
          }
        }
      }
    }
  }

  sendEndMessage(players, '.');
  if (isGridFull(grid))
    printf("Draw\n");
}

void init() {
  int grid_width, grid_height, streak_size, player_count, w;
  std::vector<Player> players;
  readConfiguration(grid_width, grid_height, streak_size, player_count,
                    players);
  forkPlayers(players);
  std::vector<std::vector<char>> grid(grid_height,
                                      std::vector<char>(grid_width, '.'));
  std::vector<gd> filled; // Maintains marked positions incrementally
  server(grid, players, streak_size, filled);
  for (int i = 0; i < player_count; i++) {
    wait(&w);
  }
}

int main() {
  init();
  return 0;
}