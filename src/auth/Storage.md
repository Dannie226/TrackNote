Credential Storage will consider two parts: email and password storage.

# Email Storage
Because we will need to send emails to users, this one is pretty simple. Just store the email in the database and make sure accessing the database by attackers is hard.

# Password Storage
We will need to transmit the password in text with TLS to the server, where it will be hashed and salted. The most secure and industry standard algorithm is Argon2id. This will hash and salt the passwords for us. 

Password hashing algorithms are designed to be computationally expensive, which actually makes the attack surface mainly on the parts surrounding the storage like the database and login form, not the storage. The database can be stolen so it must be secured and have proper permissioning. The login requests can also be attacked in many ways. A class of methods is with repeated login requests. 

These include, but do not cover: Brute force, credential stuffing, and password spraying. Most solutions will be related to the filtering of login requests, so they won't be covered here except for Multi-Factor Authentication (MFA). Brute force works by attempting many combinations of username and password. Credential stuffing will take stolen credentials and attempt to login to other sites with those same credentials. Password spraying will try common passwords across many different usernames. Solutions all are based on filtering out requests, so they won't be covered here, but MFA is a good solution to any of these breaches.

Other attacks can include DDoS because computing passwords is expensive. Timing attacks also exist where differences in code execution time can return useful information such as whether or not a user exists. A solution to this particular situation could be computing a hash on every login such as the input username when a user doesn't exist.

Most other solutions will be related to making sure the database isn't stolen.
