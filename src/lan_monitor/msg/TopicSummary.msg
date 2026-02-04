# Topic name being described.
string name

# First ROS type discovered on the topic (multiple types are rare but possible).
string type

# Fully-qualified node names publishing to this topic.
string[] publishers

# Fully-qualified node names subscribing to this topic.
string[] subscribers

# QoS metadata recorded from the first endpoint we found.
string reliability
string durability
