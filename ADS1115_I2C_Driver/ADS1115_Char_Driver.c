
/**
 *
 *
 * @author L. Rettore
 * @date 21-Dec-2026
 *
 */
#include <linux/version.h>
#include <linux/module.h>
#include <linux/init.h>
#include <linux/printk.h>
#include <linux/types.h>
#include <linux/cdev.h>
#include <linux/mutex.h>
#include <linux/i2c.h>
#include <linux/string.h>
#include <linux/delay.h>
#include <linux/fs.h> // file_operations
int ads1115_major =   0; // use dynamic major
//int ads1115_minor =   0;

#define NUM_DEV 4 //number of devices to add
#define DRIVER_NAME "ads1115"
#define PDEBUG(fmt, ...) pr_debug(fmt "\n", ##__VA_ARGS__)

MODULE_AUTHOR("Lucas Rettore"); 
MODULE_LICENSE("Dual BSD/GPL");



struct ads1115_dev {
     struct cdev cdev; 
     struct mutex lock;
    // struct class *class;
     struct i2c_client *client;
     //struct i2c_adapter *i2c_adapter;
     int data;
     int minor;
     bool removed;
     int users;
     struct device *device;
     uint8_t *kernel_buffer;
 };

static struct ads1115_dev *ads1115_device[NUM_DEV];


static struct class *ads1115_class;
struct mutex minor_lock;



/*Function prototypes*/
static int I2C_Read(struct ads1115_dev *dev, unsigned char *out_buf, unsigned int len);
static int I2C_Write(struct ads1115_dev *dev, unsigned char *buf, unsigned int len);
static int ads1115_setup_cdev(struct ads1115_dev *dev);
static ssize_t addr_show(struct device *dev,
                         struct device_attribute *attr,
                         char *buf);
static DEVICE_ATTR_RO(addr);


static int ads1115_open(struct inode *inode, struct file *filp)
{
    int minor = iminor(inode);
    struct ads1115_dev *dev;

    if (minor >= NUM_DEV)
        return -ENODEV;
    dev = ads1115_device[minor];

    if (!dev)
        return -ENODEV;

    mutex_lock(&dev->lock);
    if (dev->removed) {
        mutex_unlock(&dev->lock);
        return -ENODEV;
    }

    if (dev->users > 0) {
        mutex_unlock(&dev->lock);
        return -EBUSY;   // already open
    }

    dev->users++;
    mutex_unlock(&dev->lock);

    
    

    filp->private_data = dev;
    return 0;
}

static int ads1115_release(struct inode *inode, struct file *filp)
{
    PDEBUG("release");

    struct ads1115_dev *dev = filp->private_data;
    mutex_lock(&dev->lock);
    dev->users--;
    
    bool free_dev = false;
    if ((dev->users==0) && dev->removed)
    {
        free_dev = true;
    }
    mutex_unlock(&dev->lock);
    if (free_dev)
    {
        printk("ads1115: freeing device minor %d\n", dev->minor);
        mutex_destroy(&dev->lock);
        kfree(dev->kernel_buffer);
        kfree(dev);
    
    }
        

    return 0;
}


static ssize_t ads1115_read(struct file *filp, char __user *buf, size_t count,
                loff_t *f_pos)
{
    PDEBUG("read %zu bytes with offset %lld",count,*f_pos);

    

    if (count < 2)
        return -EINVAL;
    
    if (count > 2)
        count = 2;
    
   // Make vars
    ssize_t ret =0;

    struct ads1115_dev *dev; 
    dev = filp->private_data; 

      // Lock
    mutex_lock(&dev->lock);

    if (dev->removed) {
        mutex_unlock(&dev->lock);
        return -ENODEV;
    }


    ret = I2C_Read(dev, dev->kernel_buffer, count);
    if (ret < 0)
    {
        printk(KERN_ERR "I2C Read failed\n");
        goto unlock;
    }


    //copy to user space
    if(copy_to_user(buf, dev->kernel_buffer, ret)!=0)
    {
        printk(KERN_ERR "Failed to copy data to user space\n");
        ret = -EFAULT;
        goto unlock;
    }
           
    unlock:
    mutex_unlock(&dev->lock);
    return ret;
}

static ssize_t ads1115_write(struct file *filp, const char __user *buf, size_t count,
                loff_t *f_pos)
{
    PDEBUG("write %zu bytes with offset %lld",count,*f_pos);

    if (count != 2)
        return -EINVAL;


    struct ads1115_dev *dev; 
    dev = filp->private_data; 

    unsigned char config[3] = {0};
    int ret =0;
    

    // Lock
    mutex_lock(&dev->lock);

    if (dev->removed) {
        mutex_unlock(&dev->lock);
        return -ENODEV;
    }


    //copy from user space
    if(copy_from_user(dev->kernel_buffer, buf, count)!=0)
    {
        printk(KERN_ERR "Failed to copy data from user space\n");
        ret = -EFAULT;
        goto unlock;
    }
    //Config register address
    config[0] = 0x01; 
    //Config register value
    config[1] = dev->kernel_buffer[0];//MSB Config 
    config[2] = dev->kernel_buffer[1]; //LSB 

    ret = I2C_Write(dev, config, 3);
    if (ret < 0)
    {
        printk(KERN_ERR "I2C Write failed\n");
        goto unlock;
    }

     //Point to Conversion Register  to start conversions/readings
    config[0] = 0x00; 
    ret = I2C_Write(dev, config, 1);
    if (ret < 0)
    {
        printk(KERN_ERR "I2C Write failed during INIT\n");
        goto unlock;
    }

    msleep(10); //wait for conversion to complete

    unlock:
    mutex_unlock(&dev->lock);
    if (ret < 0)
        return ret;
    else
        return count;
}

/*long ads1115_ioctl(struct file *filp, unsigned int cmd, unsigned long arg)
{
    struct aesd_dev *dev; 
    dev = filp->private_data; 
    long ret = -ENOTTY;

    switch (cmd) {
    case XXXXX:
    struct ads1115_seekto seekto;
        if (copy_from_user(&seekto, (const void __user *)arg, sizeof(seekto))!=0)
        {
            return -EFAULT;
        }
        else
        {
        
            printk(KERN_INFO "write cmd from user: %d\n", seekto.write_cmd);
            printk(KERN_INFO "write offset from user: %d\n", seekto.write_cmd_offset);
        }
       
        break;
    }


    return ret;

}*/

/** This function reads one byte of the data from the I2C client
**
**  Arguments:
**      out_buff -> buffer wherer the data to be copied
**      len      -> Length of the data to be read
** 
*/
static int I2C_Read(struct ads1115_dev *dev, unsigned char *out_buf, unsigned int len)
{
    /*
    ** Sending Start condition, Slave address with R/W bit, 
    ** ACK/NACK and Stop condtions will be handled internally.
    */ 


    int ret = i2c_master_recv(dev->client, out_buf, len);
    
    return ret;
}

static int I2C_Write(struct ads1115_dev *dev, unsigned char *buf, unsigned int len)
{


    /*
    ** Sending Start condition, Slave address with R/W bit, 
    ** ACK/NACK and Stop condtions will be handled internally.
    */ 
    int ret = i2c_master_send(dev->client, buf, len);
    
    return ret;
}

static int ADS1115_INIT(struct ads1115_dev *dev)
{
    unsigned char config[3] = {0};
    int ret =0;
    //Config register address
    config[0] = 0x01; 

    //Config register value
    config[1] = 0x02; //MSB Config: Multiplexer default, Continuous mode , FS=+/-4.096V, 
    config[2] = 0x00; //LSB 128SPS and rest default

    ret = I2C_Write(dev, config, 3);
    if (ret < 0)
    {
        printk(KERN_ERR "I2C Write failed during INIT\n");
        return ret;
    }

    //Point to Conversion Register  to start conversions/readings
    config[0] = 0x00; 
    ret = I2C_Write(dev, config, 1);
     if (ret < 0)
    {
        printk(KERN_ERR "I2C Write failed during INIT\n");
        return ret;
    }

    msleep(10); //wait for conversion to complete
    return 0;
}

static void ads1115_remove(struct i2c_client *client)
{   
    
 
    struct ads1115_dev *dev = i2c_get_clientdata(client);

    if (!dev)
        return;

    dev_t devno = MKDEV(ads1115_major, dev->minor);

    
    
    mutex_lock(&dev->lock);
    dev->removed = true;
    mutex_unlock(&dev->lock);


   /*Remove sysfs attributes */
    if (dev->device)
        device_remove_file(dev->device, &dev_attr_addr);
   
    if (dev->cdev.ops)
        cdev_del(&dev->cdev);
    
    
    if (ads1115_class)
    {
        device_destroy(ads1115_class, devno);
    }


    i2c_set_clientdata(client, NULL);
    printk(KERN_INFO "ads1115: device removed minor %d\n", dev->minor);

    mutex_lock(&minor_lock);
    ads1115_device[dev->minor] = NULL;
    mutex_unlock(&minor_lock);

 

   // mutex_destroy(&dev->lock);
   // kfree(dev->kernel_buffer);

   
   // kfree(dev);

}

/*** This function getting called when the slave has been found
** Note : once per matching I2C device.*/
static int ads1115_probe(struct i2c_client *client)
{
    struct ads1115_dev *dev;
    dev = (struct ads1115_dev *)kzalloc(sizeof(struct ads1115_dev), GFP_KERNEL);
    if (!dev) {
        return -ENOMEM;
    }
    int ret =0;
    dev_t devno;
    

    mutex_init(&dev->lock);

    int minor = -1;

    mutex_lock(&minor_lock);
    for (int i = 0; i < NUM_DEV; i++) {
        if (ads1115_device[i] == NULL) {
            ads1115_device[i] = dev;
            dev->minor = i;
            minor = i;
            break;
        }
    }
    mutex_unlock(&minor_lock);

    if (minor < 0) {
        kfree(dev);
        return -ENOSPC;
    }


    

    dev->client = client;

    //allocate client to dev
    i2c_set_clientdata(client, dev);

    

    dev->kernel_buffer = kmalloc(2, GFP_KERNEL);
    if (!dev->kernel_buffer)
        goto err_buf;

    dev->users = 0;
    dev->removed = false;


    ret = ads1115_setup_cdev(dev);
    if (ret)
        goto err_cdev;
    

    pr_info("ads1115: client registered at 0x%02x\n", client->addr); //i2c address

    ret = ADS1115_INIT(dev);
    if (ret < 0)
        goto err_hw;

    printk(KERN_INFO "ads1115: device probed successfully minor %d\n", dev->minor);
    return 0;

    err_hw:
        devno = MKDEV(ads1115_major, dev->minor);
        device_destroy(ads1115_class, devno);
        cdev_del(&dev->cdev);
    err_cdev:
        kfree(dev->kernel_buffer);
    err_buf:
        mutex_lock(&minor_lock);
        ads1115_device[dev->minor] = NULL;
        mutex_unlock(&minor_lock);
        mutex_destroy(&dev->lock);
        
        kfree(dev);

    return ret;


}

//return i2c address
static ssize_t addr_show(struct device *dev,
                         struct device_attribute *attr,
                         char *buf)
{
    struct ads1115_dev *ads = dev_get_drvdata(dev);
    return sprintf(buf, "0x%02x\n", ads->client->addr);
}


static const struct i2c_device_id ads1115_id[] = {
        { "ads1115", 0 },
        { }
};
MODULE_DEVICE_TABLE(i2c, ads1115_id);


struct file_operations ads1115_fops = {
    .owner =    THIS_MODULE,
    .read =     ads1115_read,
    .write =    ads1115_write,
    .open =     ads1115_open,
    .release =  ads1115_release,
};

static struct i2c_driver ads1115_driver = {
        .driver = {
            .name   = DRIVER_NAME
        },
        .probe          = ads1115_probe,
        .remove         = ads1115_remove,
        .id_table       = ads1115_id,
};


static int ads1115_setup_cdev(struct ads1115_dev *dev)
{
    int err = 0;
    dev_t devno = MKDEV(ads1115_major, dev->minor);


    cdev_init(&dev->cdev, &ads1115_fops);
    dev->cdev.owner = THIS_MODULE;
    err = cdev_add (&dev->cdev, devno, 1);
    if (err) 
    {
        printk(KERN_ERR "Error %d adding ADS1115 cdev", err);
        return err;
    } 

   

    //Creating device - not using mknod
    
    dev->device = device_create(ads1115_class, NULL, devno, dev, "ads1115char_%d", dev->minor);
    if (IS_ERR(dev->device)) 
    {
        printk(KERN_ERR "Cannot create device\n");
        cdev_del(&dev->cdev);
        return PTR_ERR(dev->device);
    }

    //to return i2c address
    device_create_file(dev->device, &dev_attr_addr);
    
    return 0;
}


static int __init ads1115_init_module(void)
{
   
    dev_t dev_no;
    
    int result=0;

    result = alloc_chrdev_region(&dev_no, 0, NUM_DEV, "ads1115char");

    

    if (result < 0) {
        printk(KERN_WARNING "Can't get major\n");
        return result;
    }

   
    ads1115_major = MAJOR(dev_no);

    mutex_init(&minor_lock);

   
   // printk(KERN_INFO "ads1115: major=%d, minor=%d\n", ads1115_major, ads1115_minor);

   /*  result = ads1115_setup_cdev(&ads1115_device);

    if( result < 0 ) {
        unregister_chrdev_region(dev, 1);
        return result;
    }  */

     /* Creating struct class */
    #if LINUX_VERSION_CODE >= KERNEL_VERSION(6, 4, 0)
        // For Kernel 6.4.0 and newer (uses only one argument)
        ads1115_class = class_create("ads1115_class");
        if (IS_ERR(ads1115_class)) 
        {
            printk(KERN_ERR "Cannot create class\n");
            return PTR_ERR( ads1115_class);
        }
    #else
        // For older kernels (uses two arguments)
        ads1115_class = class_create(THIS_MODULE, "ads1115_class");
        if (IS_ERR( ads1115_class)) 
        {
        printk(KERN_ERR "Cannot create class\n");
        return PTR_ERR( ads1115_class);
        }
    #endif

     //Register the I2C driver manually
    result = i2c_add_driver(&ads1115_driver);
    if (result < 0) {
        class_destroy(ads1115_class);
        unregister_chrdev_region(MKDEV(ads1115_major, 0), NUM_DEV);
        return result;
    }



    printk(KERN_INFO "ads1115: Device and i2c Driver Insert Done\n");
    return 0;

}

static void __exit ads1115_cleanup_module(void)
{

    //Must be FIRST
    i2c_del_driver(&ads1115_driver);
    
    

    if (ads1115_class)
    {
        class_destroy(ads1115_class);
    }


    unregister_chrdev_region(MKDEV(ads1115_major, 0), NUM_DEV);

    printk(KERN_INFO "ads1115: module unloaded\n");
}



module_init(ads1115_init_module);
module_exit(ads1115_cleanup_module);
