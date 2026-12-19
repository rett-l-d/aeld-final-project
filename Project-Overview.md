

# Overview

I wrote a Char I2C driver to read data from an ADC ADS1115. The ADS board was source from Adafruit.

After my image is deployed to the board I will instal an industrial runtime to run tasks in a deterministic fashion, The runtime application will open the chardriver and read the ADC value.

The runtime will host a Webpage to display the reading value.

![Block Diagram](block_diagram.png)

# Target Build System
Plan to use Buildroot because of familiarity

# Hardware Platform
I plan to use a an OrangePi board and its I2C interface.



# Open Source Projects Used
None

# Previously Discussed Content
Plan to use aesdchar partially as a starting point implementing an additional I2C interface.

# New Content
NA



# Shared Material
NA

# Source Code Organization

Buildroot or Yocto Repository will be hosted at [Repo](https://github.com/rett-l-d/aeld-final-project)

ApplicationX code will be hosted in in a repository at [Repo](https://github.com/rett-l-d/aeld-final-project)


# Group Overview


## Team project members:

Lucas Rettore: Owner

# Schedule Page
[Schedule](https://github.com/users/rett-l-d/projects/3)