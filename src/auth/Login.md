Account creation will be initially split into two parts: Email validation and password validation.

## Email Validation
We can check the syntax of an email and accept any email that fits user@domain.tld, or we can only accept verified domains. The first will be prone to spam, while checking verified domains either requires a domain whitelist or a service that can validate emails. 

We can validate emails by checking if it has DNS records, called Mail Exchange (MX) Records. These indicate that the server is configured to receive emails. There are email validator libraries which will perform Syntax Validation, Domain and MX checks, and check STMP reachability.

Because sending emails is very cheap, at $1 per 10k emails, we won't do any extensive email validation as the main risk is getting our domain blocked by service providers. There will be a check to validate the address and tld, any another emails will be accepted.

## Password Verification
Password verification will have two main considerations: the allowed character set and the accepted password strength.

The character set will be the standard printable ASCII set, which covers the ASCII codes **[32, 126]**, which includes the space character (32). There will need to be precautions to make sure whitespace is handled correctly. Larger character sets will not be allowed because this is the most common set (or excluding spaces). It can also pose a risk of compatibility issues that will cause user lockouts.

In the future it may be prudent to move to NFKC normalization, which will convert visually identical unicode into the same representation, avoiding any unexpected behaviour for users. However zxcvbn doesn't have full support for unicode, so that won't happen for now unless we enforce composition requirements.

Passwords will need to pass a simple security test. Most sites will use requirements such as having a capital letter, symbol, and number, but I prefer using guessability. We will have a bar that shows from a tier from bad-average-good-excellent based on breakpoints time to guess. A library called zxcvbn, which is widely used in many higher security application such as password managers. There are ports for C++ which can be vendored in. The tiers will correspond to a score of (0-1)-(2)-(3)-(4) meaning [0,10^6], [10^6, 10^8], [10^8, 10^10], [10^8, inf] guesses, and registration will require an average score or higher. We will also include password length requirements, at 15 characters. This is the standard recommended by NIST SP 800-63B Revision 4 for single factor authentication. Passwords will be capped at 64 characters for computational reasons, which meets the minimum maximum length recommendation. 

After verifying that the credentials are valid, we run into a much larger issue, which is storing credentials safely, and validating login requests correctly.
