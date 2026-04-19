# znc-clientignore
A znc c++ module for filtering joins, parts, quits, kicks, bans, users and channels mode messages before sending them to your client. Optionally can be configured to filter only for specific clientids and/or channels.

## Installation
Build the module with `znc-buildmod clientignore.cpp` or if using the official docker image put the clientignore.cpp file in your /znc-data/modules directory and restart the container.

## Configuration
Send a privmsg/query to *clientignore for configuration and help. **Implemented commands are: help, add, del and list**. Type help for a list and explanation of the commands.
