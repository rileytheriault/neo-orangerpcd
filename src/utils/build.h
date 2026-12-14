//
// Created by Riley J. Theriault (she/her) on 12/13/26.
// Email: rileyjtheriault@gmail.com
//

#ifndef ORANGERPCD_BUILD_H
#define ORANGERPCD_BUILD_H

extern const char orange_package_name[];
extern const char orange_package_description[];
extern const char orange_package_target[];
extern const char orange_package_arch[];
struct orange_contact_info {
    const char * name;
    const char * email;
};
extern const struct orange_contact_info orange_package_maintainers[];
extern const struct orange_contact_info orange_security_contacts[];
#define SECURITY_CONTACT(name_str, email_str) { .name = name_str, .email = email_str },

#endif //ORANGERPCD_BUILD_H
