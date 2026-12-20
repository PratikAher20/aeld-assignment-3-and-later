/**
 * @file aesdchar.c
 * @brief Functions and data related to the AESD char driver implementation
 *
 * Based on the implementation of the "scull" device driver, found in
 * Linux Device Drivers example code.
 *
 * @author Dan Walkes
 * @date 2019-10-22
 * @copyright Copyright (c) 2019
 *
 */

#include <linux/module.h>
#include <linux/init.h>
#include <linux/printk.h>
#include <linux/types.h>
#include <linux/cdev.h>
#include <linux/fs.h> // file_operations
#include "aesdchar.h"
int aesd_major =   0; // use dynamic major
int aesd_minor =   0;

static struct aesd_dev aesd_dev1;

MODULE_AUTHOR("Pratik Aher"); /** TODO: fill in your name **/
MODULE_LICENSE("Dual BSD/GPL");

int aesd_open(struct inode *inode, struct file *filp);
int aesd_release(struct inode *inode, struct file *filp);
ssize_t aesd_read(struct file *filp, char __user *buf, size_t count, loff_t *f_pos);
ssize_t aesd_write(struct file *filp, const char __user *buf, size_t count, loff_t *f_pos);
void aesd_cleanup_module(void);

int aesd_open(struct inode *inode, struct file *filp)
{
    PDEBUG("open");

    struct aesd_dev* dev;

    dev = container_of(inode->i_cdev, struct aesd_dev, cdev);
    
	filp->private_data = dev;
	return 0;          /* success */
}

int aesd_release(struct inode *inode, struct file *filp)
{
    PDEBUG("release");
    
    return 0;
}

ssize_t aesd_read(struct file *filp, char __user *buf, size_t count,
                loff_t *f_pos)
{
    ssize_t retval = 0;
    PDEBUG("read %zu bytes with offset %lld",count,*f_pos);
    
    size_t entry_count, index;
    struct aesd_buffer_entry* entry;
    struct aesd_dev* dev = filp->private_data;

    if (*f_pos) {
        return 0;
    }

    mutex_lock(dev->lock);

    char *kern_buf = kmalloc(count, GFP_KERNEL);
    if (!kern_buf) {
        PDEBUG("Failed to allocate kernel buffer");
        mutex_unlock(dev->lock);
        return -ENOMEM;
    }

    // Zeroing out the newly allocated kernel memory
    memset(kern_buf, 0, count);

    if (!dev->buffer->full) {
        entry_count = (AESDCHAR_MAX_WRITE_OPERATIONS_SUPPORTED + dev->buffer->in_offs - dev->buffer->out_offs) % AESDCHAR_MAX_WRITE_OPERATIONS_SUPPORTED;
    } else {
        entry_count = AESDCHAR_MAX_WRITE_OPERATIONS_SUPPORTED;
    }

    retval = 0;

    // Filling the kernel buffer.
    for (size_t i = 0; i < entry_count; i += 1) {
        index = (dev->buffer->out_offs + i) % AESDCHAR_MAX_WRITE_OPERATIONS_SUPPORTED;
        entry = &dev->buffer->entry[index];

        PDEBUG("Reading entry %zu: %s (%zu bytes)", index, entry->buffptr, entry->size);

        if (retval + entry->size > count) {
            memcpy(kern_buf+retval, entry->buffptr, count - retval);
            retval = count;
            break;
        } else {
            memcpy(kern_buf+retval, entry->buffptr, entry->size);
            retval += entry->size;
        }
    }

    PDEBUG("Kernel buffer: %s (%zu bytes)", kern_buf, retval);

    // Copying the data from kernel space to user space.
    if (copy_to_user(buf, kern_buf, count)) {
        retval = -EFAULT;
    }

    if (retval > 0) {
        *f_pos += retval;
    }

    kfree(kern_buf);
    mutex_unlock(dev->lock);
    

    return retval;
}

ssize_t aesd_write(struct file *filp, const char __user *buf, size_t count,
                loff_t *f_pos)
{

    PDEBUG("write %zu bytes with offset %lld",count,*f_pos);
    
    struct aesd_dev *dev = filp->private_data;
    struct aesd_buffer_entry* entry;

    mutex_lock(dev->lock);

    // Copying data from userspace to kernel space
    if (copy_from_user(dev->write_buf + dev->write_buf_sz, buf, count)) {
        kfree(entry->buffptr);
        kfree(entry);
        mutex_unlock(dev->lock);
        return -EFAULT;
    }

    dev->write_buf_sz += count;

    // Handling partial write case
    if (dev->write_buf[dev->write_buf_sz - 1] != '\n') {
        mutex_unlock(dev->lock);
        return count;
    }

    // If newline is received.
    // Create a buffer entry in driver.
    entry = kmalloc(sizeof(struct aesd_buffer_entry), GFP_KERNEL);
    if (!entry) {
        mutex_unlock(dev->lock);
        return -ENOMEM;
    }

    // Allocating memory for driver buffer
    entry->buffptr = kmalloc(dev->write_buf_sz, GFP_KERNEL);
    entry->size = dev->write_buf_sz;

    if (!entry->buffptr) {
        kfree(entry);
        mutex_unlock(dev->lock);
        return -ENOMEM;
    }

    // Copying the data from kernel space to driver.
    memcpy((char *)entry->buffptr, dev->write_buf, dev->write_buf_sz);
    dev->write_buf_sz = 0;

    // If the buffer is full, then kfree the memory allocated by the replaced entry.
    if (dev->buffer->full) {
        struct aesd_buffer_entry* old_entry = &dev->buffer->entry[dev->buffer->out_offs];
        kfree((void*)old_entry->buffptr);
    }

    PDEBUG("Adding entry to circular buffer: %s (%zu bytes)", entry->buffptr, entry->size);

    aesd_circular_buffer_add_entry(dev->buffer, entry);

    PDEBUG("Buf in_offs, out_offs: %d, %d", dev->buffer->in_offs, dev->buffer->out_offs);
    
    mutex_unlock(dev->lock);

    return count;
}
struct file_operations aesd_fops = {
    .owner =    THIS_MODULE,
    .read =     aesd_read,
    .write =    aesd_write,
    .open =     aesd_open,
    .release =  aesd_release,
};

static int aesd_setup_cdev(struct aesd_dev *dev)
{
    int err, devno = MKDEV(aesd_major, aesd_minor);

    cdev_init(&dev->cdev, &aesd_fops);
    dev->cdev.owner = THIS_MODULE;
    dev->cdev.ops = &aesd_fops;
    err = cdev_add (&dev->cdev, devno, 1);
    if (err) {
        printk(KERN_ERR "Error %d adding aesd cdev", err);
    }
    return err;
}



int aesd_init_module(void)
{
    dev_t dev = 0;
    int result;
    result = alloc_chrdev_region(&dev, aesd_minor, 1,
            "aesdchar");
    aesd_major = MAJOR(dev);
    if (result < 0) {
        printk(KERN_WARNING "Can't get major %d\n", aesd_major);
        return result;
    }
    memset(&aesd_dev1,0,sizeof(struct aesd_dev));

    // Memory allocation for circular buffer
    aesd_dev1.buffer = kmalloc(sizeof(struct aesd_circular_buffer), GFP_KERNEL);
    if (!aesd_dev1.buffer) {
        aesd_cleanup_module();
        return -ENOMEM;
    }

    // Initialization of circular buffer
    aesd_circular_buffer_init(aesd_dev1.buffer);

    // Memory allocation for lock
    aesd_dev1.lock = kmalloc(sizeof(struct mutex), GFP_KERNEL);
    if (!aesd_dev1.lock) {
        aesd_cleanup_module();
        return -ENOMEM;
    }

    // Initialization of the lock
    mutex_init(aesd_dev1.lock);

    // Memory allocation for write buffer
    aesd_dev1.write_buf = kmalloc(MAX_WRITE_OP_LENGTH, GFP_KERNEL);

    if (!aesd_dev1.write_buf) {
        aesd_cleanup_module();
        return -ENOMEM;
    }
    
    result = aesd_setup_cdev(&aesd_dev1);

    if( result ) {
        unregister_chrdev_region(dev, 1);
    }
    return result;

}

void aesd_cleanup_module(void)
{
    dev_t devno = MKDEV(aesd_major, aesd_minor);

    cdev_del(&aesd_dev1.cdev);

    if(aesd_dev1.lock){
        mutex_destroy(aesd_dev1.lock);
        kfree(aesd_dev1.lock);
    }

    if(aesd_dev1.buffer){
        kfree(aesd_dev1.buffer);
    }

    if(aesd_dev1.write_buf){
        kfree(aesd_dev1.write_buf);
    }


    unregister_chrdev_region(devno, 1);
}



module_init(aesd_init_module);
module_exit(aesd_cleanup_module);
